// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CAccountSignInServletComp.h>


// Qt includes
#include <QtCore/QJsonObject>
#include <QtCore/QUrl>

// ACF includes
#include <iprm/IOptionsList.h>
#include <iqt/iqt.h>

// ImtCore includes
#include <imtauth/COAuthAuthorizationServer.h>
#include <imtauth/ExternalHttp.h>
#include <imtauth/SignInPage.h>
#include <imtauthgql/InternalGqlRequest.h>
#include <imthttp/CHttpRequest.h>
#include <imthttp/CHttpResponse.h>
#include <imthttp/IProtocolEngine.h>
#include <imtrest/CRateLimitedServletComp.h>


namespace imtauthgql
{


namespace
{


constexpr const char* s_logCategory = "AccountSignInServlet";
constexpr qsizetype s_maxBodySize = 16 * 1024;
constexpr qsizetype s_maxAcceptLanguageSize = 1024;
const QByteArray s_contentType = QByteArrayLiteral("text/html; charset=utf-8");


QByteArray GetHeader(const QMap<QByteArray, QByteArray>& headers, const QByteArray& name)
{
	for (auto iterator = headers.cbegin(); iterator != headers.cend(); ++iterator){
		if (iterator.key().compare(name, Qt::CaseInsensitive) == 0){
			return iterator.value();
		}
	}

	return QByteArray();
}


} // namespace


// public static members

const QByteArray CAccountSignInServletComp::s_signInAction = QByteArrayLiteral("AccountSignIn");


// public static methods

QByteArray CAccountSignInServletComp::GetCookieName(bool isSecure)
{
	// A cookie with the prefix is accepted over HTTPS only
	return isSecure ? QByteArrayLiteral("__Host-ImtAccount") : QByteArrayLiteral("ImtAccount");
}


QByteArray CAccountSignInServletComp::FindLanguage(const QByteArray& acceptLanguage, const iprm::IOptionsList& languages)
{
	QByteArray retVal;
	double bestQuality = 0;

	const QByteArrayList ranges = acceptLanguage.left(s_maxAcceptLanguageSize).split(',');
	for (const QByteArray& range : ranges){
		const QByteArrayList parts = range.split(';');
		const QByteArray tag = parts.first().trimmed().toLower().replace('-', '_');

		double quality = 1;
		for (const QByteArray& part : parts.mid(1)){
			const QByteArray parameter = part.trimmed().toLower();
			if (parameter.startsWith("q=")){
				quality = parameter.mid(2).toDouble();
			}
		}

		// Of equal ones the first counts
		if (tag.isEmpty() || !(quality > bestQuality)){
			continue;
		}

		const QByteArray language = tag.split('_').first();
		QByteArray languageId;
		for (int index = 0; index < languages.GetOptionsCount(); ++index){
			const QByteArray optionId = languages.GetOptionId(index);
			if (optionId.toLower() == tag){
				languageId = optionId;

				break;
			}

			if (languageId.isEmpty() && optionId.toLower().split('_').first() == language){
				languageId = optionId;
			}
		}

		if (!languageId.isEmpty()){
			retVal = languageId;
			bestQuality = quality;
		}
	}

	return retVal;
}


// protected methods

// reimplemented (imtrest::CHttpServletCompBase)

imthttp::ConstResponsePtr CAccountSignInServletComp::OnGet(
			const QByteArray& /*commandId*/,
			const imthttp::IRequest::CommandParams& commandParams,
			const HeadersMap& headers,
			const imthttp::CHttpRequest& request) const
{
	PageContext context = {request, QByteArray(), FindPageLanguage(QByteArray(), request)};
	if (m_signInControllerCompPtr->GetSignInUrl().isEmpty()){
		return ShowMessage(imthttp::IProtocolEngine::SC_NOT_FOUND, QT_TRANSLATE_NOOP("CAccountSignInServletComp", "Not available"), QT_TRANSLATE_NOOP("CAccountSignInServletComp", "The sign-in in the browser is not configured on this server."), context);
	}

	const QByteArray state = commandParams.value(QByteArrayLiteral("state"));
	if (!FindSignIn(state, context)){
		return ShowMessage(imthttp::IProtocolEngine::SC_OK, QT_TRANSLATE_NOOP("CAccountSignInServletComp", "Sign-in expired"), QT_TRANSLATE_NOOP("CAccountSignInServletComp", "The sign-in took too long or was already finished. Start it again in the application."), context);
	}

	imtauth::IAccountSignInController::BrowserAccount account;
	const QByteArray browserKey = imtauth::ExternalHttp::ReadCookie(GetHeader(headers, "cookie"), GetCookieName(IsSecure()));
	if (m_signInControllerCompPtr->FindBrowserAccount(browserKey, account)){
		return ShowConfirmation(state, account, context);
	}

	return ShowSignInForm(state, QString(), QString(), context);
}


imthttp::ConstResponsePtr CAccountSignInServletComp::OnPost(
			const QByteArray& /*commandId*/,
			const imthttp::IRequest::CommandParams& /*commandParams*/,
			const HeadersMap& headers,
			const imthttp::CHttpRequest& request) const
{
	PageContext context = {request, QByteArray(), FindPageLanguage(QByteArray(), request)};
	const QString signInUrl = m_signInControllerCompPtr->GetSignInUrl();
	if (signInUrl.isEmpty()){
		return ShowMessage(imthttp::IProtocolEngine::SC_NOT_FOUND, QT_TRANSLATE_NOOP("CAccountSignInServletComp", "Not available"), QT_TRANSLATE_NOOP("CAccountSignInServletComp", "The sign-in in the browser is not configured on this server."), context);
	}

	// Every browser names the origin of a form: another site can neither sign this browser in nor confirm a sign-in with it
	const QString origin = QString::fromUtf8(GetHeader(headers, "origin")).toLower();
	if (origin != imtauth::SignInPage::GetOrigin(QUrl(signInUrl))){
		SendWarningMessage(0, QStringLiteral("A form from '%1' was refused, the sign-in page is '%2'").arg(origin.left(200), signInUrl), s_logCategory);

		return ShowMessage(imthttp::IProtocolEngine::SC_FORBIDDEN, QT_TRANSLATE_NOOP("CAccountSignInServletComp", "Invalid request"), QT_TRANSLATE_NOOP("CAccountSignInServletComp", "The form was not sent from this server."), context);
	}

	const QByteArray body = request.GetBody();
	if (body.size() > s_maxBodySize){
		return ShowMessage(imthttp::IProtocolEngine::SC_PAYLOAD_TOO_LARGE, QT_TRANSLATE_NOOP("CAccountSignInServletComp", "Invalid request"), QT_TRANSLATE_NOOP("CAccountSignInServletComp", "The request is too large."), context);
	}

	const QMap<QByteArray, QByteArray> form = imtauth::COAuthAuthorizationServer::ParseForm(body);
	const QByteArray state = form.value("state");
	const QByteArray action = form.value("action");
	const QByteArray browserKey = imtauth::ExternalHttp::ReadCookie(GetHeader(headers, "cookie"), GetCookieName(IsSecure()));

	if (!FindSignIn(state, context)){
		return ShowMessage(imthttp::IProtocolEngine::SC_OK, QT_TRANSLATE_NOOP("CAccountSignInServletComp", "Sign-in expired"), QT_TRANSLATE_NOOP("CAccountSignInServletComp", "The sign-in took too long or was already finished. Start it again in the application."), context);
	}

	if (action == "cancel"){
		m_signInControllerCompPtr->CancelSignIn(state);

		return ShowMessage(imthttp::IProtocolEngine::SC_OK, QT_TRANSLATE_NOOP("CAccountSignInServletComp", "Sign-in cancelled"), QT_TRANSLATE_NOOP("CAccountSignInServletComp", "You can close this page."), context);
	}

	if (action == "other"){
		return ShowSignInForm(state, QString(), QString(), context);
	}

	if (action == "continue"){
		return ShowResult(m_signInControllerCompPtr->ContinueSignIn(state, browserKey), context);
	}

	// The body as the request limit reads it: a hidden name would let a client guess passwords with the general limit only
	if (action != s_signInAction || !imtrest::CRateLimitedServletComp::IsSensitive(body, {s_signInAction})){
		return ShowMessage(imthttp::IProtocolEngine::SC_BAD_REQUEST, QT_TRANSLATE_NOOP("CAccountSignInServletComp", "Invalid request"), QT_TRANSLATE_NOOP("CAccountSignInServletComp", "The form is not complete."), context);
	}

	return SignIn(form, browserKey, context);
}


// private methods

imthttp::ConstResponsePtr CAccountSignInServletComp::SignIn(
			const QMap<QByteArray, QByteArray>& form,
			const QByteArray& browserKey,
			const PageContext& context) const
{
	const QByteArray state = form.value("state");
	const QString login = QString::fromUtf8(form.value("login")).trimmed();
	const QString password = QString::fromUtf8(form.value("password"));
	const QString code = QString::fromUtf8(form.value("code")).trimmed();

	if (login.isEmpty() || password.isEmpty()){
		return ShowSignInForm(state, login, Translate(context, QT_TRANSLATE_NOOP("CAccountSignInServletComp", "Enter your user name and password.")), context);
	}

	QJsonObject input;
	input["login"] = login;
	input["password"] = password;
	input["productId"] = QString::fromUtf8(context.productId);
	input["systemUseNotificationAccepted"] = true;
	if (!code.isEmpty()){
		input["mfaCode"] = code;
	}

	QJsonObject variables;
	variables["input"] = input;

	QList<const imtgql::IGqlRequestHandler*> handlers;
	for (int index = 0; index < m_requestHandlersCompPtr.GetCount(); ++index){
		handlers.append(m_requestHandlersCompPtr[index]);
	}

	const QByteArray applicationId = m_applicationInfoCompPtr.IsValid()
				? m_applicationInfoCompPtr->GetApplicationAttribute(ibase::IApplicationInfo::AA_APPLICATION_ID).toUtf8()
				: QByteArray();

	QJsonObject authorization;
	QString message;
	QString errorMessage;
	const bool isAnswered = m_gqlContextCreatorCompPtr.IsValid() && InternalGqlRequest::Execute(
				*m_gqlContextCreatorCompPtr,
				handlers,
				applicationId,
				"query AccountSignIn($input: AuthorizationInput) { Authorization(input: $input) { userId token passwordExpired accountDisabled mfaRequired mfaSetupRequired externalProviderRequired { id name } } }",
				variables,
				QByteArray(),
				authorization,
				message,
				errorMessage,
				context.languageId);
	if (!errorMessage.isEmpty()){
		SendErrorMessage(0, QStringLiteral("The sign-in could not be checked: %1").arg(errorMessage), s_logCategory);
	}

	const QString requiredProvider = authorization.value("externalProviderRequired").toObject().value("name").toString();
	const QByteArray accessToken = authorization.value("token").toString().toUtf8();
	if (!isAnswered){
		// The message of the handler is the one the client shows (wrong password, locked account, ...)
		if (message.isEmpty()){
			message = Translate(context, QT_TRANSLATE_NOOP("CAccountSignInServletComp", "The sign-in could not be checked. Try again later."));
		}
	}
	else if (!requiredProvider.isEmpty()){
		message = Translate(context, QT_TRANSLATE_NOOP("CAccountSignInServletComp", "Your organization signs in with %1. Start the sign-in again in the application and choose it there.")).arg(requiredProvider);
	}
	else if (authorization.value("accountDisabled").toBool()){
		message = Translate(context, QT_TRANSLATE_NOOP("CAccountSignInServletComp", "The account is disabled."));
	}
	else if (authorization.value("mfaSetupRequired").toBool()){
		message = Translate(context, QT_TRANSLATE_NOOP("CAccountSignInServletComp", "Your account needs a second factor. Sign in with your password in the application once to set it up."));
	}
	else if (authorization.value("mfaRequired").toBool()){
		message = Translate(context, QT_TRANSLATE_NOOP("CAccountSignInServletComp", "Enter your password and the code from your authenticator app."));
	}
	else if (authorization.value("passwordExpired").toBool()){
		message = Translate(context, QT_TRANSLATE_NOOP("CAccountSignInServletComp", "The password has expired. Change it in the application, then sign in again."));
	}
	else if (accessToken.isEmpty()){
		SendErrorMessage(0, QStringLiteral("The sign-in gave no session"), s_logCategory);
		message = Translate(context, QT_TRANSLATE_NOOP("CAccountSignInServletComp", "The sign-in could not be checked. Try again later."));
	}

	if (!message.isEmpty()){
		return ShowSignInForm(state, login, message, context);
	}

	QByteArray newBrowserKey = browserKey;
	const imtauth::IAccountSignInController::SignInStatus status = m_signInControllerCompPtr->CompleteSignIn(state, accessToken, !code.isEmpty(), newBrowserKey);

	return ShowResult(status, context, &newBrowserKey);
}


imthttp::ConstResponsePtr CAccountSignInServletComp::ShowSignInForm(
			const QByteArray& state,
			const QString& login,
			const QString& message,
			const PageContext& context) const
{
	const QString productName = GetProductName(context.productId).toHtmlEscaped();
	const QString title = TranslateToHtml(context, QT_TRANSLATE_NOOP("CAccountSignInServletComp", "Sign in to %1")).arg(productName);
	const QString messageHtml = message.isEmpty() ? QString() : QStringLiteral("<p class=\"error\">%1</p>").arg(message.toHtmlEscaped());

	const QString page = QStringLiteral(
				"<!DOCTYPE html><html lang=\"%7\"><head><meta charset=\"utf-8\">"
				"<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
				"<title>%1</title>%2"
				"</head><body><main>"
				"<h1>%1</h1>"
				"<p>%8</p>"
				"%3"
				"<form method=\"post\" autocomplete=\"on\">"
				"<input type=\"hidden\" name=\"state\" value=\"%4\">"
				"<label for=\"login\">%9</label><input type=\"text\" id=\"login\" name=\"login\" value=\"%5\" autocomplete=\"username\" required>"
				"<label for=\"password\">%10</label><input type=\"password\" id=\"password\" name=\"password\" autocomplete=\"current-password\" required>"
				"<label for=\"code\">%11</label><input type=\"text\" id=\"code\" name=\"code\" autocomplete=\"one-time-code\" inputmode=\"numeric\">"
				"<div class=\"buttons\"><button type=\"submit\" name=\"action\" value=\"%6\" class=\"allow\">%12</button>"
				"<button type=\"submit\" name=\"action\" value=\"cancel\" formnovalidate>%13</button></div>"
				"</form></main></body></html>")
				.arg(title,
					imtauth::SignInPage::GetStyle(),
					messageHtml,
					QString::fromUtf8(state).toHtmlEscaped(),
					login.toHtmlEscaped(),
					QString::fromUtf8(s_signInAction),
					GetHtmlLanguage(context),
					TranslateToHtml(context, QT_TRANSLATE_NOOP("CAccountSignInServletComp", "Sign in only if you started this in %1 yourself.")).arg(productName),
					TranslateToHtml(context, QT_TRANSLATE_NOOP("CAccountSignInServletComp", "User name")),
					TranslateToHtml(context, QT_TRANSLATE_NOOP("CAccountSignInServletComp", "Password")),
					TranslateToHtml(context, QT_TRANSLATE_NOOP("CAccountSignInServletComp", "Code from your authenticator app, if two-factor authentication is on")),
					TranslateToHtml(context, QT_TRANSLATE_NOOP("CAccountSignInServletComp", "Sign in")),
					TranslateToHtml(context, QT_TRANSLATE_NOOP("CAccountSignInServletComp", "Cancel")));

	return CreatePage(imthttp::IProtocolEngine::SC_OK, page, context);
}


imthttp::ConstResponsePtr CAccountSignInServletComp::ShowConfirmation(
			const QByteArray& state,
			const imtauth::IAccountSignInController::BrowserAccount& account,
			const PageContext& context) const
{
	const QString accountName = account.name.isEmpty() || account.name == account.login
				? account.login
				: QStringLiteral("%1 (%2)").arg(account.name, account.login);

	const QString productName = GetProductName(context.productId).toHtmlEscaped();
	const QString title = TranslateToHtml(context, QT_TRANSLATE_NOOP("CAccountSignInServletComp", "Sign in to %1")).arg(productName);
	const QString page = QStringLiteral(
				"<!DOCTYPE html><html lang=\"%5\"><head><meta charset=\"utf-8\">"
				"<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
				"<title>%1</title>%2"
				"</head><body><main>"
				"<h1>%1</h1>"
				"<p>%3</p>"
				"<p>%6</p>"
				"<form method=\"post\">"
				"<input type=\"hidden\" name=\"state\" value=\"%4\">"
				"<div class=\"buttons\"><button type=\"submit\" name=\"action\" value=\"continue\" class=\"allow\">%7</button>"
				"<button type=\"submit\" name=\"action\" value=\"cancel\">%8</button></div>"
				"<button type=\"submit\" name=\"action\" value=\"other\" class=\"provider\">%9</button>"
				"</form></main></body></html>")
				.arg(title,
					imtauth::SignInPage::GetStyle(),
					TranslateToHtml(context, QT_TRANSLATE_NOOP("CAccountSignInServletComp", "You are signed in as %1.")).arg(QStringLiteral("<b>%1</b>").arg(accountName.toHtmlEscaped())),
					QString::fromUtf8(state).toHtmlEscaped(),
					GetHtmlLanguage(context),
					TranslateToHtml(context, QT_TRANSLATE_NOOP("CAccountSignInServletComp", "Continue only if you started this in %1 yourself: the application gets access with your account.")).arg(productName),
					TranslateToHtml(context, QT_TRANSLATE_NOOP("CAccountSignInServletComp", "Continue")),
					TranslateToHtml(context, QT_TRANSLATE_NOOP("CAccountSignInServletComp", "Cancel")),
					TranslateToHtml(context, QT_TRANSLATE_NOOP("CAccountSignInServletComp", "Use another account")));

	return CreatePage(imthttp::IProtocolEngine::SC_OK, page, context);
}


imthttp::ConstResponsePtr CAccountSignInServletComp::ShowMessage(int status, const char* title, const char* message, const PageContext& context) const
{
	return CreatePage(status, imtauth::SignInPage::CreateMessagePage(Translate(context, title), Translate(context, message)), context);
}


imthttp::ConstResponsePtr CAccountSignInServletComp::ShowResult(
			imtauth::IAccountSignInController::SignInStatus status,
			const PageContext& context,
			const QByteArray* browserKeyPtr) const
{
	const char* message = nullptr;
	switch (status){
	case imtauth::IAccountSignInController::SS_SIGNED_IN:
		message = QT_TRANSLATE_NOOP("CAccountSignInServletComp", "You are signed in. Return to the application to continue.");
		break;
	case imtauth::IAccountSignInController::SS_NOT_CONFIGURED:
		message = QT_TRANSLATE_NOOP("CAccountSignInServletComp", "The sign-in in the browser is not configured on this server.");
		break;
	case imtauth::IAccountSignInController::SS_EXPIRED:
		message = QT_TRANSLATE_NOOP("CAccountSignInServletComp", "The sign-in took too long or was already finished. Start it again in the application.");
		break;
	case imtauth::IAccountSignInController::SS_BROWSER_NOT_SIGNED_IN:
		message = QT_TRANSLATE_NOOP("CAccountSignInServletComp", "You are no longer signed in in this browser. Start the sign-in again in the application.");
		break;
	default:
		message = QT_TRANSLATE_NOOP("CAccountSignInServletComp", "The sign-in cannot be completed at the moment. Start it again in the application.");
		break;
	}

	const char* title = (status == imtauth::IAccountSignInController::SS_SIGNED_IN)
				? QT_TRANSLATE_NOOP("CAccountSignInServletComp", "Signed in")
				: QT_TRANSLATE_NOOP("CAccountSignInServletComp", "Sign-in failed");

	return CreatePage(imthttp::IProtocolEngine::SC_OK, imtauth::SignInPage::CreateMessagePage(Translate(context, title), Translate(context, message)), context, browserKeyPtr);
}


imthttp::ConstResponsePtr CAccountSignInServletComp::CreatePage(
			int status,
			const QString& page,
			const PageContext& context,
			const QByteArray* browserKeyPtr) const
{
	imthttp::ConstResponsePtr retVal;
	retVal.SetPtr(context.request.GetProtocolEngine().CreateResponse(context.request, status, page.toUtf8(), s_contentType).PopInterfacePtr());

	imthttp::CHttpResponse* httpResponsePtr = dynamic_cast<imthttp::CHttpResponse*>(const_cast<imthttp::IResponse*>(retVal.GetPtr()));
	if (httpResponsePtr == nullptr){
		SendErrorMessage(0, QStringLiteral("The headers of the page could not be set"), s_logCategory);

		return retVal;
	}

	imthttp::IResponse::Headers headers = httpResponsePtr->GetHeaders();
	const QMap<QByteArray, QByteArray> securityHeaders = imtauth::SignInPage::GetSecurityHeaders();
	for (auto iterator = securityHeaders.cbegin(); iterator != securityHeaders.cend(); ++iterator){
		headers.insert(iterator.key(), iterator.value());
	}

	if (browserKeyPtr != nullptr){
		// Without an age the cookie ends with the browser, and at the latest with the lifetime on the server.
		// The key is base64url: no character of it needs quoting in a cookie.
		const bool isSecure = IsSecure();
		QByteArray cookie = GetCookieName(isSecure) + '=' + *browserKeyPtr + QByteArrayLiteral("; Path=/; HttpOnly; SameSite=Lax");
		if (isSecure){
			cookie += QByteArrayLiteral("; Secure");
		}

		if (browserKeyPtr->isEmpty()){
			cookie += QByteArrayLiteral("; Max-Age=0");
		}

		headers.insert(QByteArrayLiteral("set-cookie"), cookie);
	}

	httpResponsePtr->SetHeaders(headers);

	return retVal;
}


QString CAccountSignInServletComp::GetProductName(const QByteArray& productId) const
{
	if (!productId.isEmpty()){
		// The name comes from the catalog of the administrator and not from the application: the user decides by it
		const QString productName = m_clientProductCatalogCompPtr.IsValid() ? m_clientProductCatalogCompPtr->GetClientProductName(productId).trimmed() : QString();

		return productName.isEmpty() ? QString::fromUtf8(productId) : productName;
	}

	return m_applicationInfoCompPtr.IsValid()
				? m_applicationInfoCompPtr->GetApplicationAttribute(ibase::IApplicationInfo::AA_APPLICATION_NAME)
				: QString();
}


bool CAccountSignInServletComp::FindSignIn(const QByteArray& state, PageContext& context) const
{
	imtauth::IAccountSignInController::PendingSignIn signIn;
	if (!m_signInControllerCompPtr->FindSignIn(state, signIn)){
		return false;
	}

	context.productId = signIn.productId;
	context.languageId = FindPageLanguage(signIn.languageId, context.request);

	return true;
}


QByteArray CAccountSignInServletComp::FindPageLanguage(const QByteArray& applicationLanguageId, const imthttp::CHttpRequest& request) const
{
	if (!m_translationManagerCompPtr.IsValid()){
		return QByteArray();
	}

	const iprm::IOptionsList& languages = m_translationManagerCompPtr->GetLanguagesInfo();
	if (!applicationLanguageId.isEmpty()){
		const QByteArray languageId = FindLanguage(applicationLanguageId, languages);
		// The texts are English themselves, so the list may have no entry for it
		if (!languageId.isEmpty() || applicationLanguageId.toLower().replace('-', '_').split('_').first() == "en"){
			return languageId;
		}
	}

	return FindLanguage(request.GetHeaderValue("accept-language"), languages);
}


QString CAccountSignInServletComp::GetHtmlLanguage(const PageContext& context) const
{
	//: Code of the language these texts are translated to, for the attribute "lang" of the page
	return TranslateToHtml(context, QT_TRANSLATE_NOOP("CAccountSignInServletComp", "en"));
}


QString CAccountSignInServletComp::Translate(const PageContext& context, const char* text) const
{
	// Without a known language the text stays English, not the language of the server
	if (context.languageId.isEmpty()){
		return QString::fromUtf8(text);
	}

	return QString::fromUtf8(iqt::GetTranslation(m_translationManagerCompPtr.GetPtr(), text, context.languageId, "CAccountSignInServletComp"));
}


QString CAccountSignInServletComp::TranslateToHtml(const PageContext& context, const char* text) const
{
	return Translate(context, text).toHtmlEscaped();
}


bool CAccountSignInServletComp::IsSecure() const
{
	return QUrl(m_signInControllerCompPtr->GetSignInUrl()).scheme() == QStringLiteral("https");
}


} // namespace imtauthgql


