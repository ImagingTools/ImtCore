// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <iprm/IOptionsList.h>
#include <iqt/ITranslationManager.h>

// ImtCore includes
#include <imtauth/IAccountSignInController.h>
#include <imtauth/IClientProductCatalog.h>
#include <imtgql/IGqlContextCreator.h>
#include <imtgql/IGqlRequestHandler.h>
#include <imtrest/CHttpServletCompBase.h>


namespace imtauthgql
{


/**
	Sign-in page of the server for the applications that open it in the browser (imtauth::CAccountLoginControllerComp).

	The page runs the GraphQL query Authorization of the application, so lockout, disabled accounts, expired passwords, the
	second factor and LDAP apply as in the client. A browser that is signed in already is asked to confirm the account only.
	The system use notification was accepted in the client: BeginExternalLogin refuses the sign-in without it.

	\ingroup imtauthgql
*/
class CAccountSignInServletComp: public imtrest::CHttpServletCompBase
{
public:
	typedef imtrest::CHttpServletCompBase BaseClass;

	I_BEGIN_COMPONENT(CAccountSignInServletComp);
		I_ASSIGN(m_signInControllerCompPtr, "SignInController", "Sign-ins waiting for the user and browsers signed in already", true, "ExternalLoginController");
		I_ASSIGN(m_gqlContextCreatorCompPtr, "GqlContextCreator", "Creates the context of a GraphQL request from its headers", true, "AuthenticationManager");
		I_ASSIGN_MULTI_0(m_requestHandlersCompPtr, "RequestHandlers", "GraphQL handlers of Authorization", true);
		I_ASSIGN(m_translationManagerCompPtr, "TranslationManager", "Translates the page into the language of the application or of the browser; without it the page is English", false, "TranslationManager");
		I_ASSIGN(m_clientProductCatalogCompPtr, "ClientProductCatalog", "Names of the applications; without it the page shows their product IDs", false, "ClientProductCatalog");
	I_END_COMPONENT;

	/**
		Name of the cookie with the key of the browser. Over HTTPS its prefix ties it to this host.
	*/
	static QByteArray GetCookieName(bool isSecure);

	/**
		Language of the list the browser prefers (RFC 9110, Accept-Language), e.g. "de_DE" for "de-AT"; empty if none fits.
	*/
	static QByteArray FindLanguage(const QByteArray& acceptLanguage, const iprm::IOptionsList& languages);

	/**
		Action of the form with the password. List it in SensitiveOperations of the server framework: the request limit
		recognizes a sign-in by a name in its body (imtrest::CRateLimitedServletComp), and this servlet accepts a password
		only in a body in which the limit sees the name.
	*/
	static const QByteArray s_signInAction;

protected:
	// reimplemented (imtrest::CHttpServletCompBase)
	virtual imthttp::ConstResponsePtr OnGet(
				const QByteArray& commandId,
				const imthttp::IRequest::CommandParams& commandParams,
				const HeadersMap& headers,
				const imthttp::CHttpRequest& request) const override;
	virtual imthttp::ConstResponsePtr OnPost(
				const QByteArray& commandId,
				const imthttp::IRequest::CommandParams& commandParams,
				const HeadersMap& headers,
				const imthttp::CHttpRequest& request) const override;

private:
	/**
		What the texts of a page depend on.
	*/
	struct PageContext
	{
		const imthttp::CHttpRequest& request;
		QByteArray productId;
		/// Empty for English.
		QByteArray languageId;
	};

private:
	imthttp::ConstResponsePtr SignIn(const QMap<QByteArray, QByteArray>& form, const QByteArray& browserKey, const PageContext& context) const;

	/**
		Form with user name, password and code.
		\param message	[optional] why the last attempt failed.
	*/
	imthttp::ConstResponsePtr ShowSignInForm(
				const QByteArray& state,
				const QString& login,
				const QString& message,
				const PageContext& context) const;

	/**
		Question whether to go on with the account of this browser.
	*/
	imthttp::ConstResponsePtr ShowConfirmation(
				const QByteArray& state,
				const imtauth::IAccountSignInController::BrowserAccount& account,
				const PageContext& context) const;

	/**
		Page without a form.
		\param title, message	English texts, see Translate.
	*/
	imthttp::ConstResponsePtr ShowMessage(int status, const char* title, const char* message, const PageContext& context) const;
	imthttp::ConstResponsePtr ShowResult(
				imtauth::IAccountSignInController::SignInStatus status,
				const PageContext& context,
				const QByteArray* browserKeyPtr = nullptr) const;

	/**
		\param browserKeyPtr	[optional] new key for the cookie of the browser; an empty key removes the cookie.
	*/
	imthttp::ConstResponsePtr CreatePage(int status, const QString& page, const PageContext& context, const QByteArray* browserKeyPtr = nullptr) const;
	QString GetProductName(const QByteArray& productId) const;

	/**
		Product and language of a sign-in that waits for the user.
		\return false if there is none; the context stays as it is.
	*/
	bool FindSignIn(const QByteArray& state, PageContext& context) const;

	/**
		Language of the page: that of the application the user comes from, else the one the browser prefers; empty for English.
	*/
	QByteArray FindPageLanguage(const QByteArray& applicationLanguageId, const imthttp::CHttpRequest& request) const;
	QString GetHtmlLanguage(const PageContext& context) const;
	QString Translate(const PageContext& context, const char* text) const;
	QString TranslateToHtml(const PageContext& context, const char* text) const;
	bool IsSecure() const;

private:
	I_REF(imtauth::IAccountSignInController, m_signInControllerCompPtr);
	I_REF(imtgql::IGqlContextCreator, m_gqlContextCreatorCompPtr);
	I_MULTIREF(imtgql::IGqlRequestHandler, m_requestHandlersCompPtr);
	I_REF(iqt::ITranslationManager, m_translationManagerCompPtr);
	I_REF(imtauth::IClientProductCatalog, m_clientProductCatalogCompPtr);
};


} // namespace imtauthgql


