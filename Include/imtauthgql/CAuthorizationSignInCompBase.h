// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauth/IAccountLockoutController.h>
#include <imtauth/IMfaManager.h>
#include <imtauth/IPasswordPolicy.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Authorization_fwd.h>


namespace imtauthgql
{


/**
	Protection of the sign-in with a password: account lockout, password lifetime and second factor.
	One component function can hold only a limited number of static objects (MSVC C2603), and the authorization
	controller reached it.
*/
class CAuthorizationSignInCompBase: public sdl::V1_0::imtauth::CAuthorizationGqlHandlerCompBase
{
public:
	typedef sdl::V1_0::imtauth::CAuthorizationGqlHandlerCompBase BaseClass;

	I_BEGIN_BASE_COMPONENT(CAuthorizationSignInCompBase);
		I_ASSIGN(m_accountLockoutControllerCompPtr, "AccountLockoutController", "Account lockout controller limiting consecutive invalid access attempts", false, "AccountLockoutController");
		I_ASSIGN(m_passwordPolicyCompPtr, "PasswordPolicy", "Password policy for password lifetime checks", false, "PasswordPolicy");
		I_ASSIGN(m_mfaManagerCompPtr, "MfaManager", "Second factor of the sign-in with a password (TOTP and recovery codes)", false, "MfaManager");
	I_END_COMPONENT;

protected:
	I_REF(imtauth::IAccountLockoutController, m_accountLockoutControllerCompPtr);
	I_REF(imtauth::IPasswordPolicy, m_passwordPolicyCompPtr);
	I_REF(imtauth::IMfaManager, m_mfaManagerCompPtr);
};


} // namespace imtauthgql


