// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtbase/IObjectCollection.h>
#include <imtauth/IMfaManager.h>
#include <imtauth/IUserVerificationCodeSender.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Users_fwd.h>


namespace imtauthgql
{


/**
	Part of the references of the user controller: one component function can hold only a limited number of static
	objects (MSVC C2603), and the controller reached it.
*/
class CUserControllerCompBase: public sdl::V1_0::imtauth::CUsersGqlHandlerCompBase
{
public:
	typedef sdl::V1_0::imtauth::CUsersGqlHandlerCompBase BaseClass;

	I_BEGIN_BASE_COMPONENT(CUserControllerCompBase);
		I_ASSIGN(m_sessionCollectionCompPtr, "SessionCollection", "Sessions of the users: a new password closes the other sessions of the user", false, "SessionCollection");
		I_ASSIGN(m_registrationCodeSenderCompPtr, "RegistrationCodeSender", "Sends the code that confirms the e-mail of a self-registered account", false, "RegistrationCodeSender");
		I_ASSIGN(m_registrationNoticeSenderCompPtr, "RegistrationNoticeSender", "Tells the owner of an e-mail in use that somebody tried to register an account with it", false, "RegistrationNoticeSender");
		I_ASSIGN(m_isRegistrationConfirmationRequiredAttrPtr, "RequireRegistrationConfirmation", "A self-registered account is created only after the code sent to its e-mail is confirmed", false, true);
		I_ASSIGN(m_mfaManagerCompPtr, "MfaManager", "Second factor of the users: a password change with the old password asks for the code outside of an own session", false, "MfaManager");
	I_END_COMPONENT;

protected:
	I_REF(imtbase::IObjectCollection, m_sessionCollectionCompPtr);
	I_REF(imtauth::IUserVerificationCodeSender, m_registrationCodeSenderCompPtr);
	I_REF(imtauth::IUserVerificationCodeSender, m_registrationNoticeSenderCompPtr);
	I_ATTR(bool, m_isRegistrationConfirmationRequiredAttrPtr);
	I_REF(imtauth::IMfaManager, m_mfaManagerCompPtr);
};


} // namespace imtauthgql


