// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtrest/CHttpServletCompBase.h>
#include <imtauth/IExternalLoginController.h>
#include <imtauth/IJwtSessionController.h>


namespace imtauthgql
{


/**
	Front-channel logout URI of the external identity providers (OpenID Connect Front-Channel Logout 1.0;
	Microsoft Entra ID signs out this way, it has no back-channel logout).

	When the user signs out at the provider, the provider loads this page in a hidden frame of the browser. The
	sessions are found by the browser key the callback page left in a cookie (CExternalLoginCallbackServletComp), or
	by the 'iss' and 'sid' query parameters if the provider sends them. They are removed from the session controller,
	the cookie is cleared. The answer is always 200 and never cached, so the provider goes on with the next application.

	The cookie only reaches the frame where the browser allows third-party cookies: where it blocks them, and the
	provider sends no 'sid', the sessions stay open until they expire.
*/
class CExternalFrontchannelLogoutServletComp: public imtrest::CHttpServletCompBase
{
public:
	typedef imtrest::CHttpServletCompBase BaseClass;

	I_BEGIN_COMPONENT(CExternalFrontchannelLogoutServletComp);
		I_ASSIGN(m_externalLoginControllerCompPtr, "ExternalLoginController", "Knows the sessions of the external accounts and of the browsers", true, "ExternalLoginController");
		I_ASSIGN(m_jwtSessionControllerCompPtr, "JwtSessionController", "Sessions of the server, the ended ones are removed", true, "JwtSessionController");
	I_END_COMPONENT;

	/**
		Value of a cookie in a Cookie header ("a=1; b=2"), empty if it is not there.
	*/
	static QByteArray GetCookie(const QByteArray& cookieHeader, const QByteArray& name);

protected:
	// reimplemented (imtrest::CHttpServletCompBase)
	virtual imtrest::ConstResponsePtr OnGet(
				const QByteArray& commandId,
				const imtrest::IRequest::CommandParams& commandParams,
				const HeadersMap& headers,
				const imtrest::CHttpRequest& request) const override;

private:
	imtrest::ConstResponsePtr CreateResponse(bool isBrowserKeySent, const imtrest::CHttpRequest& request) const;

private:
	I_REF(imtauth::IExternalLoginController, m_externalLoginControllerCompPtr);
	I_REF(imtauth::IJwtSessionController, m_jwtSessionControllerCompPtr);
};


} // namespace imtauthgql


