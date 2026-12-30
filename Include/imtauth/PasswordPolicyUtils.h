// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QDateTime>

// ImtCore includes
#include <imtauth/IPasswordPolicy.h>
#include <imtauth/IUserInfo.h>


namespace imtauth
{


/**
	Store the hash of a new password and record the change: the previous hash goes to the
	password history and the change time is set, so the password lifetime starts now.

	\param passwordPolicyPtr Optional policy; without it only the change time is recorded.
*/
inline void StoreNewPasswordHash(IUserInfo& userInfo, const QByteArray& passwordHash, const IPasswordPolicy* passwordPolicyPtr)
{
	const QByteArray previousPasswordHash = userInfo.GetPasswordHash();
	userInfo.SetPasswordHash(passwordHash);

	if (passwordPolicyPtr != nullptr){
		passwordPolicyPtr->OnPasswordChanged(userInfo, previousPasswordHash);
	}
	else{
		userInfo.SetPasswordChangedAt(QDateTime::currentDateTimeUtc());
		userInfo.SetMustChangePassword(false);
	}
}


/**
	Store the hash of a password an administrator sets for another user. If the policy makes such passwords temporary,
	the user must change it at the first sign-in.
	A password the user sets for himself goes to StoreNewPasswordHash.
*/
inline void StoreAssignedPasswordHash(IUserInfo& userInfo, const QByteArray& passwordHash, const IPasswordPolicy* passwordPolicyPtr)
{
	StoreNewPasswordHash(userInfo, passwordHash, passwordPolicyPtr);

	if (passwordPolicyPtr != nullptr && passwordPolicyPtr->IsAssignedPasswordTemporary()){
		userInfo.SetMustChangePassword(true);
	}
}


/**
	Check a new password against the policy: strength and reuse.
	The minimum password age is not checked here: it applies only to a change by the user.

	\param passwordPolicyPtr Optional policy; without it every password is accepted.
	\param violatedRuleIds Receives the IDs of the violated rules.
	\return false if the policy refuses the password.
*/
inline bool CheckNewPassword(
			const IPasswordPolicy* passwordPolicyPtr,
			const IUserInfo& userInfo,
			const QByteArray& login,
			const QString& password,
			QStringList& violatedRuleIds)
{
	if (passwordPolicyPtr == nullptr){
		return true;
	}

	if (!passwordPolicyPtr->ValidatePasswordStrength(login, password, violatedRuleIds)){
		return false;
	}

	if (passwordPolicyPtr->IsPasswordReused(userInfo, login, password.toUtf8())){
		violatedRuleIds << QStringLiteral("PasswordReused");

		return false;
	}

	return true;
}


/**
	Check a password candidate against the given strength rules, as CPasswordPolicyControllerComp does.
	Meant for a client that only knows the published rules, so it can tell the user before the password is sent:
	the blocklist is not published and is not checked here, so the server-side check stays authoritative.

	\return IDs of the violated rules, the same as IPasswordPolicy::ValidatePasswordStrength reports; empty if none.
*/
inline QStringList GetViolatedStrengthRules(
			const IPasswordPolicy::StrengthRules& rules,
			const QByteArray& login,
			const QString& password)
{
	QStringList violatedRuleIds;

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

	return violatedRuleIds;
}


} // namespace imtauth


