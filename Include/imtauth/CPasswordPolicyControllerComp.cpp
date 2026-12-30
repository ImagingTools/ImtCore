// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CPasswordPolicyControllerComp.h>


// Qt includes
#include <QtCore/QFile>
#include <QtCore/QTextStream>

// ImtCore includes
#include <imtauth/CommonPasswords.h>
#include <imtauth/PasswordHashUtils.h>


namespace imtauth
{


// public methods

// reimplemented (imtauth::IPasswordPolicy)

IPasswordPolicy::StrengthRules CPasswordPolicyControllerComp::GetStrengthRules() const
{
	StrengthRules retVal;

	retVal.minLength = GetMinPasswordLength();
	retVal.maxLength = m_maxPasswordLengthAttrPtr.IsValid() ? *m_maxPasswordLengthAttrPtr : PasswordPolicyDefaults::MAX_PASSWORD_LENGTH;
	retVal.requireLowercase = m_requireLowercaseAttrPtr.IsValid() ? *m_requireLowercaseAttrPtr : PasswordPolicyDefaults::REQUIRE_LOWERCASE;
	retVal.requireUppercase = m_requireUppercaseAttrPtr.IsValid() ? *m_requireUppercaseAttrPtr : PasswordPolicyDefaults::REQUIRE_UPPERCASE;
	retVal.requireDigit = m_requireDigitAttrPtr.IsValid() ? *m_requireDigitAttrPtr : PasswordPolicyDefaults::REQUIRE_DIGIT;
	retVal.requireSpecialChar = IsSettingEnabled(
				m_requireSpecialCharParamCompPtr.GetPtr(),
				m_requireSpecialCharAttrPtr.IsValid() ? *m_requireSpecialCharAttrPtr : PasswordPolicyDefaults::REQUIRE_SPECIAL_CHAR);
	retVal.rejectLoginAsPassword = m_rejectLoginAsPasswordAttrPtr.IsValid() ? *m_rejectLoginAsPasswordAttrPtr : PasswordPolicyDefaults::REJECT_LOGIN_AS_PASSWORD;
	retVal.blocklistUsed = !m_blockedPasswords.isEmpty() || (m_useCommonPasswordListAttrPtr.IsValid() ? *m_useCommonPasswordListAttrPtr : PasswordPolicyDefaults::USE_COMMON_PASSWORD_LIST);

	return retVal;
}


bool CPasswordPolicyControllerComp::ValidatePasswordStrength(const QByteArray& login, const QString& password, QStringList& violatedRuleIds) const
{
	violatedRuleIds.clear();

	StrengthRules rules = GetStrengthRules();

	if (password.length() < rules.minLength){
		violatedRuleIds << QStringLiteral("MinLength");
	}

	if (rules.maxLength > 0 && password.length() > rules.maxLength){
		violatedRuleIds << QStringLiteral("MaxLength");
	}

	bool hasLowercase = false;
	bool hasUppercase = false;
	bool hasDigit = false;
	bool hasSpecialChar = false;
	for (const QChar& character : password){
		if (character.isLower()){
			hasLowercase = true;
		}
		else if (character.isUpper()){
			hasUppercase = true;
		}
		// ASCII digits only: the client mirrors this rule and has no Unicode digit table
		else if (character >= QLatin1Char('0') && character <= QLatin1Char('9')){
			hasDigit = true;
		}
		else if (!character.isSpace()){
			hasSpecialChar = true;
		}
	}

	if (rules.requireLowercase && !hasLowercase){
		violatedRuleIds << QStringLiteral("LowercaseRequired");
	}

	if (rules.requireUppercase && !hasUppercase){
		violatedRuleIds << QStringLiteral("UppercaseRequired");
	}

	if (rules.requireDigit && !hasDigit){
		violatedRuleIds << QStringLiteral("DigitRequired");
	}

	if (rules.requireSpecialChar && !hasSpecialChar){
		violatedRuleIds << QStringLiteral("SpecialCharRequired");
	}

	if (rules.rejectLoginAsPassword && !login.isEmpty() && password.compare(QString(login), Qt::CaseInsensitive) == 0){
		violatedRuleIds << QStringLiteral("LoginAsPassword");
	}

	if (IsBlockedPassword(password)){
		violatedRuleIds << QStringLiteral("BlocklistedPassword");
	}

	return violatedRuleIds.isEmpty();
}


bool CPasswordPolicyControllerComp::IsPasswordReused(const IUserInfo& userInfo, const QByteArray& login, const QByteArray& password) const
{
	// Without a history only a password that must be changed is compared: it may not be kept as the new one
	int historyDepth = GetPasswordHistoryDepth();
	if (historyDepth <= 0 && !userInfo.MustChangePassword()){
		return false;
	}

	if (!m_passwordHasherCompPtr.IsValid() && !m_hashCalculatorCompPtr.IsValid()){
		// Misconfigured: the rule cannot be checked, so refuse rather than let a remembered password through
		return true;
	}

	QByteArrayList storedHashes;
	storedHashes << userInfo.GetPasswordHash();
	storedHashes << userInfo.GetPasswordHistory().mid(0, historyDepth);

	for (const QByteArray& storedHash : std::as_const(storedHashes)){
		// A new user has no password yet
		if (storedHash.isEmpty()){
			continue;
		}

		const imtcrypt::IPasswordHasher::VerificationResult result = VerifyPasswordHash(
					m_passwordHasherCompPtr.GetPtr(), m_hashCalculatorCompPtr.GetPtr(), login, password, storedHash);

		// A remembered hash that cannot be checked is not a mismatch: refuse rather than let a remembered password through
		if (IsPasswordMatch(result) || result == imtcrypt::IPasswordHasher::VR_UNVERIFIABLE){
			return true;
		}
	}

	return false;
}


bool CPasswordPolicyControllerComp::IsPasswordChangeAllowed(const IUserInfo& userInfo) const
{
	int minPasswordAge = GetMinPasswordAge();
	if (minPasswordAge <= 0){
		return true;
	}

	QDateTime passwordChangedAt = userInfo.GetPasswordChangedAt();
	if (!passwordChangedAt.isValid()){
		return true;
	}

	if (userInfo.MustChangePassword()){
		return true;
	}

	return passwordChangedAt.addDays(minPasswordAge) <= QDateTime::currentDateTimeUtc();
}


IPasswordPolicy::LifetimeStatus CPasswordPolicyControllerComp::GetPasswordLifetimeStatus(const IUserInfo& userInfo, int& daysUntilExpiration) const
{
	daysUntilExpiration = -1;

	if (userInfo.MustChangePassword()){
		const int temporaryPasswordLifetime = GetTemporaryPasswordLifetime();
		const QDateTime assignedAt = userInfo.GetPasswordChangedAt();
		if (temporaryPasswordLifetime > 0 && assignedAt.isValid() && assignedAt.addDays(temporaryPasswordLifetime) <= QDateTime::currentDateTimeUtc()){
			return LS_TEMPORARY_EXPIRED;
		}

		return LS_CHANGE_REQUIRED;
	}

	int maxPasswordAge = GetMaxPasswordAge();
	if (maxPasswordAge <= 0){
		return LS_OK;
	}

	QDateTime passwordChangedAt = userInfo.GetPasswordChangedAt();
	if (!passwordChangedAt.isValid()){
		// Legacy user without a stored password change timestamp;
		// expiration is enforced starting from the next password change.
		return LS_OK;
	}

	QDateTime expirationTime = passwordChangedAt.addDays(maxPasswordAge);
	QDateTime currentTime = QDateTime::currentDateTimeUtc();
	if (expirationTime <= currentTime){
		return LS_EXPIRED;
	}

	// Rounded up: a password that expires in a few hours still has 1 day, not 0
	const qint64 secondsPerDay = 24 * 60 * 60;
	daysUntilExpiration = static_cast<int>((currentTime.secsTo(expirationTime) + secondsPerDay - 1) / secondsPerDay);

	int warningPeriod = m_expirationWarningPeriodAttrPtr.IsValid() ? *m_expirationWarningPeriodAttrPtr : PasswordPolicyDefaults::EXPIRATION_WARNING_PERIOD;
	if (warningPeriod > 0 && daysUntilExpiration <= warningPeriod){
		return LS_EXPIRES_SOON;
	}

	return LS_OK;
}


bool CPasswordPolicyControllerComp::IsAssignedPasswordTemporary() const
{
	const bool attributeValue = m_temporaryAssignedPasswordsAttrPtr.IsValid() ? *m_temporaryAssignedPasswordsAttrPtr : PasswordPolicyDefaults::TEMPORARY_ASSIGNED_PASSWORDS;

	return IsSettingEnabled(m_temporaryAssignedPasswordsParamCompPtr.GetPtr(), attributeValue);
}


int CPasswordPolicyControllerComp::GetTemporaryPasswordLifetime() const
{
	const int attributeValue = m_temporaryPasswordLifetimeAttrPtr.IsValid() ? *m_temporaryPasswordLifetimeAttrPtr : PasswordPolicyDefaults::TEMPORARY_PASSWORD_LIFETIME;

	return GetSettingValue(m_temporaryPasswordLifetimeParamCompPtr.GetPtr(), attributeValue, 0, PasswordPolicyDefaults::MAX_TEMPORARY_PASSWORD_LIFETIME_SETTING);
}


int CPasswordPolicyControllerComp::GetPasswordHistoryDepth() const
{
	const int attributeValue = m_passwordHistoryDepthAttrPtr.IsValid() ? *m_passwordHistoryDepthAttrPtr : PasswordPolicyDefaults::PASSWORD_HISTORY_DEPTH;

	return GetSettingValue(m_passwordHistoryDepthParamCompPtr.GetPtr(), attributeValue, 0, PasswordPolicyDefaults::MAX_PASSWORD_HISTORY_DEPTH_SETTING);
}


void CPasswordPolicyControllerComp::OnPasswordChanged(IUserInfo& userInfo, const QByteArray& previousPasswordHash) const
{
	int historyDepth = GetPasswordHistoryDepth();

	QByteArrayList passwordHistory = userInfo.GetPasswordHistory();
	if (historyDepth > 0 && !previousPasswordHash.isEmpty()){
		passwordHistory.prepend(previousPasswordHash);
	}

	while (passwordHistory.size() > historyDepth){
		passwordHistory.removeLast();
	}

	userInfo.SetPasswordHistory(passwordHistory);
	userInfo.SetPasswordChangedAt(QDateTime::currentDateTimeUtc());
	userInfo.SetMustChangePassword(false);
}


// private methods

int CPasswordPolicyControllerComp::GetMinPasswordLength() const
{
	const int attributeValue = m_minPasswordLengthAttrPtr.IsValid() ? *m_minPasswordLengthAttrPtr : PasswordPolicyDefaults::MIN_PASSWORD_LENGTH;
	const int maxLength = m_maxPasswordLengthAttrPtr.IsValid() ? *m_maxPasswordLengthAttrPtr : PasswordPolicyDefaults::MAX_PASSWORD_LENGTH;
	const int effectiveAttributeValue = (maxLength > 0) ? qMin(attributeValue, maxLength) : attributeValue;
	const int effectiveFloor = (maxLength > 0) ? qMin(PasswordPolicyDefaults::MIN_PASSWORD_LENGTH_SETTING_FLOOR, maxLength) : PasswordPolicyDefaults::MIN_PASSWORD_LENGTH_SETTING_FLOOR;

	return GetSettingValue(
				m_minPasswordLengthParamCompPtr.GetPtr(),
				effectiveAttributeValue,
				effectiveFloor,
				(maxLength > 0) ? maxLength : 1024);
}


int CPasswordPolicyControllerComp::GetMinPasswordAge() const
{
	const int attributeValue = m_minPasswordAgeAttrPtr.IsValid() ? *m_minPasswordAgeAttrPtr : PasswordPolicyDefaults::MIN_PASSWORD_AGE;

	return GetSettingValue(m_minPasswordAgeParamCompPtr.GetPtr(), attributeValue, 0, 3650);
}


int CPasswordPolicyControllerComp::GetMaxPasswordAge() const
{
	const int attributeValue = m_maxPasswordAgeAttrPtr.IsValid() ? *m_maxPasswordAgeAttrPtr : PasswordPolicyDefaults::MAX_PASSWORD_AGE;

	return GetSettingValue(m_maxPasswordAgeParamCompPtr.GetPtr(), attributeValue, 0, 3650);
}


bool CPasswordPolicyControllerComp::IsBlockedPassword(const QString& password) const
{
	if (!m_blockedPasswords.isEmpty() && m_blockedPasswords.contains(password.toLower())){
		return true;
	}

	const bool useCommonPasswordList = m_useCommonPasswordListAttrPtr.IsValid() ? *m_useCommonPasswordListAttrPtr : PasswordPolicyDefaults::USE_COMMON_PASSWORD_LIST;

	return useCommonPasswordList && IsCommonPassword(password);
}


int CPasswordPolicyControllerComp::GetSettingValue(const imeas::INumericValue* paramPtr, int fallback, int minValue, int maxValue)
{
	if (paramPtr == nullptr){
		return fallback;
	}

	const imath::CVarVector values = paramPtr->GetValues();
	if (values.GetElementsCount() < 1){
		return fallback;
	}

	return qBound(minValue, qRound(values[0]), maxValue);
}


bool CPasswordPolicyControllerComp::IsSettingEnabled(const iprm::IEnableableParam* paramPtr, bool fallback)
{
	return (paramPtr != nullptr) ? paramPtr->IsEnabled() : fallback;
}


// protected methods

// reimplemented (icomp::CComponentBase)

void CPasswordPolicyControllerComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	m_blockedPasswords.clear();

	QString blocklistFilePath = m_blocklistFilePathAttrPtr.IsValid() ? *m_blocklistFilePathAttrPtr : QString();
	if (blocklistFilePath.isEmpty()){
		return;
	}

	QFile blocklistFile(blocklistFilePath);
	if (!blocklistFile.open(QIODevice::ReadOnly | QIODevice::Text)){
		return;
	}

	QTextStream stream(&blocklistFile);
	while (!stream.atEnd()){
		QString blockedPassword = stream.readLine().trimmed().toLower();
		if (!blockedPassword.isEmpty()){
			m_blockedPasswords.insert(blockedPassword);
		}
	}
}


} // namespace imtauth


