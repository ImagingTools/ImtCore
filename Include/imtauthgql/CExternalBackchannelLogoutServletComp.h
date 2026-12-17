// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtrest/CHttpServletCompBase.h>
#include <imtauth/IExternalLoginController.h>
#include <imtauth/IJwtSessionController.h>


namespace imtauthgql
{


/**
	Back-channel logout URI of the external identity providers (OpenID Connect Back-Channel Logout 1.0).

	The provider posts a signed logout token (form field 'logout_token') when the user signs out there. The
	controller verifies the token and names the sessions it ends; they are removed from the session controller.
	The answer is 200 when the token was accepted, 400 otherwise (2.8 of the specification). It is never cached.
*/
class CExternalBackchannelLogoutServletComp: public imtrest::CHttpServletCompBase
{
public:
	typedef imtrest::CHttpServletCompBase BaseClass;

	I_BEGIN_COMPONENT(CExternalBackchannelLogoutServletComp);
		I_ASSIGN(m_externalLoginControllerCompPtr, "ExternalLoginController", "Verifies the logout token and knows the sessions of the external accounts", true, "ExternalLoginController");
		I_ASSIGN(m_jwtSessionControllerCompPtr, "JwtSessionController", "Sessions of the server, the ended ones are removed", true, "JwtSessionController");
	I_END_COMPONENT;

protected:
	// reimplemented (imtrest::CHttpServletCompBase)
	virtual imtrest::ConstResponsePtr OnPost(
				const QByteArray& commandId,
				const imtrest::IRequest::CommandParams& commandParams,
				const HeadersMap& headers,
				const imtrest::CHttpRequest& request) const override;

private:
	imtrest::ConstResponsePtr CreateResponse(bool isAccepted, const QString& errorDescription, const imtrest::CHttpRequest& request) const;

private:
	I_REF(imtauth::IExternalLoginController, m_externalLoginControllerCompPtr);
	I_REF(imtauth::IJwtSessionController, m_jwtSessionControllerCompPtr);
};


} // namespace imtauthgql


