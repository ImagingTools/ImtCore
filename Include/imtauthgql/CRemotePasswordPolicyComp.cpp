// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CRemotePasswordPolicyComp.h>


// ImtCore includes
#include <imtauth/PasswordPolicyUtils.h>
#include <imtgql/CGqlRequest.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Users.h>


namespace imtauthgql
{


// public methods

// reimplemented (imtauth::IPasswordPolicy)

imtauth::IPasswordPolicy::StrengthRules CRemotePasswordPolicyComp::GetStrengthRules() const
{
	StrengthRules rules;
	int historyDepth = 0;
	RequestPolicy(rules, historyDepth);

	return rules;
}


bool CRemotePasswordPolicyComp::ValidatePasswordStrength(const QByteArray& login, const QString& password, QStringList& violatedRuleIds) const
{
	violatedRuleIds = imtauth::GetViolatedStrengthRules(GetStrengthRules(), login, password);

	return violatedRuleIds.isEmpty();
}


bool CRemotePasswordPolicyComp::IsPasswordReused(const imtauth::IUserInfo& /*userInfo*/, const QByteArray& /*login*/, const QByteArray& /*password*/) const
{
	// The password history is known to the server only
	return false;
}


bool CRemotePasswordPolicyComp::IsPasswordChangeAllowed(const imtauth::IUserInfo& /*userInfo*/) const
{
	// The minimum password age is checked by the server
	return true;
}


imtauth::IPasswordPolicy::LifetimeStatus CRemotePasswordPolicyComp::GetPasswordLifetimeStatus(const imtauth::IUserInfo& /*userInfo*/, int& daysUntilExpiration) const
{
	// The password lifetime is checked by the server at sign-in
	daysUntilExpiration = -1;

	return LS_OK;
}


bool CRemotePasswordPolicyComp::IsAssignedPasswordTemporary() const
{
	// The server that stores the password decides
	return false;
}


int CRemotePasswordPolicyComp::GetTemporaryPasswordLifetime() const
{
	// The password lifetime is checked by the server at sign-in
	return 0;
}


int CRemotePasswordPolicyComp::GetPasswordHistoryDepth() const
{
	StrengthRules rules;
	int historyDepth = 0;
	RequestPolicy(rules, historyDepth);

	return historyDepth;
}


void CRemotePasswordPolicyComp::OnPasswordChanged(imtauth::IUserInfo& /*userInfo*/, const QByteArray& /*previousPasswordHash*/) const
{
	// The password history is kept by the server
}


// private methods

bool CRemotePasswordPolicyComp::RequestPolicy(StrengthRules& rules, int& historyDepth) const
{
	namespace userssdl = sdl::V1_0::imtauth;

	userssdl::GetPasswordPolicyRequestArguments arguments;
	arguments.input.emplace();

	imtgql::CGqlRequest gqlRequest;
	if (!userssdl::CGetPasswordPolicyGqlRequest::SetupGqlRequest(gqlRequest, arguments)){
		return false;
	}

	typedef userssdl::CPasswordPolicyPayload Response;

	QString errorMessage;
	Response response = SendModelRequest<Response>(gqlRequest, errorMessage);
	if (!errorMessage.isEmpty()){
		SendWarningMessage(0, QStringLiteral("Password policy could not be requested: %1").arg(errorMessage), "CRemotePasswordPolicyComp");

		return false;
	}

	rules.minLength = response.minLength.value_or(0);
	rules.maxLength = response.maxLength.value_or(0);
	rules.requireLowercase = response.requireLowercase.value_or(false);
	rules.requireUppercase = response.requireUppercase.value_or(false);
	rules.requireDigit = response.requireDigit.value_or(false);
	rules.requireSpecialChar = response.requireSpecialChar.value_or(false);
	rules.rejectLoginAsPassword = response.rejectLoginAsPassword.value_or(false);
	rules.blocklistUsed = response.blocklistUsed.value_or(false);
	historyDepth = response.historyDepth.value_or(0);

	return true;
}


} // namespace imtauthgql


