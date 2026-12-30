// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QSet>

// ACF includes
#include <icomp/CComponentBase.h>
#include <iprm/IEnableableParam.h>

// ACF-Solutions includes
#include <imeas/INumericValue.h>

// ImtCore includes
#include <imtauth/IPasswordPolicy.h>
#include <imtcrypt/IHashGenerator.h>
#include <imtcrypt/IPasswordHasher.h>


namespace imtauth
{


/**
	Defaults of the password policy attributes.

	ACF applies the default value passed to I_ASSIGN only for obligatory attributes,
	so for these optional ones the value is also needed wherever an unset attribute
	is read. Both places use these constants, so they cannot drift apart.
*/
namespace PasswordPolicyDefaults
{

const int MIN_PASSWORD_LENGTH = 8;
const int MAX_PASSWORD_LENGTH = 128;
const bool REQUIRE_LOWERCASE = false;
const bool REQUIRE_UPPERCASE = false;
const bool REQUIRE_DIGIT = false;
const bool REQUIRE_SPECIAL_CHAR = false;
const bool REJECT_LOGIN_AS_PASSWORD = true;
const int PASSWORD_HISTORY_DEPTH = 5;
const int MIN_PASSWORD_AGE = 0;
const int MAX_PASSWORD_AGE = 0;
const int EXPIRATION_WARNING_PERIOD = 14;
const bool USE_COMMON_PASSWORD_LIST = true;
const bool TEMPORARY_ASSIGNED_PASSWORDS = false;
const int TEMPORARY_PASSWORD_LIFETIME = 0;

/// Lowest minimum length a setting of the server may give (NIST SP 800-63B)
const int MIN_PASSWORD_LENGTH_SETTING_FLOOR = 8;
/// Highest history depth a setting of the server may give: each remembered hash costs a verification
const int MAX_PASSWORD_HISTORY_DEPTH_SETTING = 24;
/// Longest lifetime of a temporary password a setting of the server may give, in days
const int MAX_TEMPORARY_PASSWORD_LIFETIME_SETTING = 365;

} // namespace PasswordPolicyDefaults


class CPasswordPolicySettingsCompBase: public icomp::CComponentBase
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_BASE_COMPONENT(CPasswordPolicySettingsCompBase);
		I_ASSIGN(m_minPasswordLengthParamCompPtr, "MinPasswordLengthParam", "Minimum password length, a setting of the server (at least 8); MinPasswordLength when unset", false, "MinPasswordLengthParam");
		I_ASSIGN(m_passwordHistoryDepthParamCompPtr, "PasswordHistoryDepthParam", "Remembered password generations, a setting of the server (0-24); PasswordHistoryDepth when unset", false, "PasswordHistoryDepthParam");
		I_ASSIGN(m_minPasswordAgeParamCompPtr, "MinPasswordAgeParam", "Minimum password age in days, a setting of the server; MinPasswordAge when unset", false, "MinPasswordAgeParam");
		I_ASSIGN(m_maxPasswordAgeParamCompPtr, "MaxPasswordAgeParam", "Maximum password age in days (0 = no expiry), a setting of the server; MaxPasswordAge when unset", false, "MaxPasswordAgeParam");
		I_ASSIGN(m_requireSpecialCharParamCompPtr, "RequireSpecialCharParam", "Require at least one special character, a setting of the server; RequireSpecialChar when unset", false, "RequireSpecialCharParam");
		I_ASSIGN(m_temporaryAssignedPasswordsAttrPtr, "TemporaryAssignedPasswords", "A password an administrator sets for another user must be changed at the first sign-in", false, PasswordPolicyDefaults::TEMPORARY_ASSIGNED_PASSWORDS);
		I_ASSIGN(m_temporaryAssignedPasswordsParamCompPtr, "TemporaryAssignedPasswordsParam", "Passwords set by an administrator are temporary, a setting of the server; TemporaryAssignedPasswords when unset", false, "TemporaryAssignedPasswordsParam");
		I_ASSIGN(m_temporaryPasswordLifetimeAttrPtr, "TemporaryPasswordLifetime", "Days a password that must be changed can still be used for this change (0 = unlimited)", false, PasswordPolicyDefaults::TEMPORARY_PASSWORD_LIFETIME);
		I_ASSIGN(m_temporaryPasswordLifetimeParamCompPtr, "TemporaryPasswordLifetimeParam", "Lifetime of a temporary password in days, a setting of the server (0-365); TemporaryPasswordLifetime when unset", false, "TemporaryPasswordLifetimeParam");
		I_ASSIGN(m_passwordHasherCompPtr, "PasswordHasher", "Password hashing, to recognize a reused password among salted hashes", false, "PasswordHasher");
		I_ASSIGN(m_hashCalculatorCompPtr, "HashCalculator", "Generator of the hashes of the older format (MD5 of login and password), used without a password hasher", false, "HashCalculator");
	I_END_COMPONENT;

protected:
	I_REF(imeas::INumericValue, m_minPasswordLengthParamCompPtr);
	I_REF(imeas::INumericValue, m_passwordHistoryDepthParamCompPtr);
	I_REF(imeas::INumericValue, m_minPasswordAgeParamCompPtr);
	I_REF(imeas::INumericValue, m_maxPasswordAgeParamCompPtr);
	I_REF(iprm::IEnableableParam, m_requireSpecialCharParamCompPtr);
	I_ATTR(bool, m_temporaryAssignedPasswordsAttrPtr);
	I_REF(iprm::IEnableableParam, m_temporaryAssignedPasswordsParamCompPtr);
	I_ATTR(int, m_temporaryPasswordLifetimeAttrPtr);
	I_REF(imeas::INumericValue, m_temporaryPasswordLifetimeParamCompPtr);
	// In the base class: one more reference in the component exceeds the MSVC limit of local statics (C2603)
	I_REF(imtcrypt::IPasswordHasher, m_passwordHasherCompPtr);
	I_REF(imtcrypt::IHashGenerator, m_hashCalculatorCompPtr);
};


/**
	Configurable password policy component implementing password strength,
	password history (reuse) and password lifetime checks according to
	IEC 62443-4-2 CR 1.7 (SL-C 1-4).

	All lifetime restrictions are disabled by default (attribute value 0),
	so existing deployments are not affected unless explicitly configured.

	The minimum length, the history depth, the password ages, the special character and the temporary passwords can also
	be given by parameters (settings of the server, read on every check), which take precedence over the attributes. A
	number that is missing falls back to the attribute; a minimum length below 8 is raised to 8.
*/
class CPasswordPolicyControllerComp:
			public CPasswordPolicySettingsCompBase,
			virtual public imtauth::IPasswordPolicy
{
public:
	typedef CPasswordPolicySettingsCompBase BaseClass;

	I_BEGIN_COMPONENT(CPasswordPolicyControllerComp);
		I_REGISTER_INTERFACE(imtauth::IPasswordPolicy);
		I_ASSIGN(m_minPasswordLengthAttrPtr, "MinPasswordLength", "Minimum password length", false, PasswordPolicyDefaults::MIN_PASSWORD_LENGTH);
		I_ASSIGN(m_maxPasswordLengthAttrPtr, "MaxPasswordLength", "Maximum password length (0 = unlimited)", false, PasswordPolicyDefaults::MAX_PASSWORD_LENGTH);
		I_ASSIGN(m_requireLowercaseAttrPtr, "RequireLowercase", "Require at least one lowercase letter", false, PasswordPolicyDefaults::REQUIRE_LOWERCASE);
		I_ASSIGN(m_requireUppercaseAttrPtr, "RequireUppercase", "Require at least one uppercase letter", false, PasswordPolicyDefaults::REQUIRE_UPPERCASE);
		I_ASSIGN(m_requireDigitAttrPtr, "RequireDigit", "Require at least one digit", false, PasswordPolicyDefaults::REQUIRE_DIGIT);
		I_ASSIGN(m_requireSpecialCharAttrPtr, "RequireSpecialChar", "Require at least one special character", false, PasswordPolicyDefaults::REQUIRE_SPECIAL_CHAR);
		I_ASSIGN(m_rejectLoginAsPasswordAttrPtr, "RejectLoginAsPassword", "Reject passwords equal to the login", false, PasswordPolicyDefaults::REJECT_LOGIN_AS_PASSWORD);
		I_ASSIGN(m_blocklistFilePathAttrPtr, "BlocklistFilePath", "Path to a text file with blocked passwords (one per line)", false, "");
		I_ASSIGN(m_useCommonPasswordListAttrPtr, "UseCommonPasswordList", "Refuse the frequently used passwords of the compiled-in list", false, PasswordPolicyDefaults::USE_COMMON_PASSWORD_LIST);
		I_ASSIGN(m_passwordHistoryDepthAttrPtr, "PasswordHistoryDepth", "Number of previous password generations that may not be reused (0 = disabled)", false, PasswordPolicyDefaults::PASSWORD_HISTORY_DEPTH);
		I_ASSIGN(m_minPasswordAgeAttrPtr, "MinPasswordAge", "Minimum password age in days before the password may be changed again (0 = disabled)", false, PasswordPolicyDefaults::MIN_PASSWORD_AGE);
		I_ASSIGN(m_maxPasswordAgeAttrPtr, "MaxPasswordAge", "Maximum password age in days before the password expires (0 = disabled)", false, PasswordPolicyDefaults::MAX_PASSWORD_AGE);
		I_ASSIGN(m_expirationWarningPeriodAttrPtr, "ExpirationWarningPeriod", "Number of days before expiration to prompt the user to change the password (0 = disabled)", false, PasswordPolicyDefaults::EXPIRATION_WARNING_PERIOD);
	I_END_COMPONENT;

	// reimplemented (imtauth::IPasswordPolicy)
	virtual StrengthRules GetStrengthRules() const override;
	virtual bool ValidatePasswordStrength(const QByteArray& login, const QString& password, QStringList& violatedRuleIds) const override;
	virtual bool IsPasswordReused(const IUserInfo& userInfo, const QByteArray& login, const QByteArray& password) const override;
	virtual bool IsPasswordChangeAllowed(const IUserInfo& userInfo) const override;
	virtual LifetimeStatus GetPasswordLifetimeStatus(const IUserInfo& userInfo, int& daysUntilExpiration) const override;
	virtual bool IsAssignedPasswordTemporary() const override;
	virtual int GetTemporaryPasswordLifetime() const override;
	virtual int GetPasswordHistoryDepth() const override;
	virtual void OnPasswordChanged(IUserInfo& userInfo, const QByteArray& previousPasswordHash) const override;

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;

private:
	I_ATTR(int, m_minPasswordLengthAttrPtr);
	I_ATTR(int, m_maxPasswordLengthAttrPtr);
	I_ATTR(bool, m_requireLowercaseAttrPtr);
	I_ATTR(bool, m_requireUppercaseAttrPtr);
	I_ATTR(bool, m_requireDigitAttrPtr);
	I_ATTR(bool, m_requireSpecialCharAttrPtr);
	I_ATTR(bool, m_rejectLoginAsPasswordAttrPtr);
	I_ATTR(QString, m_blocklistFilePathAttrPtr);
	I_ATTR(bool, m_useCommonPasswordListAttrPtr);
	I_ATTR(int, m_passwordHistoryDepthAttrPtr);
	I_ATTR(int, m_minPasswordAgeAttrPtr);
	I_ATTR(int, m_maxPasswordAgeAttrPtr);
	I_ATTR(int, m_expirationWarningPeriodAttrPtr);

private:
	int GetMinPasswordLength() const;
	int GetMinPasswordAge() const;
	int GetMaxPasswordAge() const;
	bool IsBlockedPassword(const QString& password) const;

	/**
		Value of a setting of the server, or the fallback if the setting is not given or not a whole number.
	*/
	static int GetSettingValue(const imeas::INumericValue* paramPtr, int fallback, int minValue, int maxValue);

	/**
		Switch of the settings of the server, or the fallback if the setting is not given.
	*/
	static bool IsSettingEnabled(const iprm::IEnableableParam* paramPtr, bool fallback);

	QSet<QString> m_blockedPasswords;
};


} // namespace imtauth

