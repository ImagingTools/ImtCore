// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CAccountSignInServletComp.h>


// Qt includes
#include <QtCore/QJsonObject>
#include <QtCore/QUrl>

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


// protected methods

// reimplemented (imtrest::CHttpServletCompBase)

imthttp::ConstResponsePtr CAccountSignInServletComp::OnGet(
			const QByteArray& /*commandId*/,
			const imthttp::IRequest::CommandParams& commandParams,
			const HeadersMap& headers,
			const imthttp::CHttpRequest& request) const
{
	if (m_signInControllerCompPtr->GetSignInUrl().isEmpty()){
		return ShowMessage(imthttp::IProtocolEngine::SC_NOT_FOUND, QStringLiteral("Not available"), QStringLiteral("The sign-in in the browser is not configured on this server."), request);
	}

	const QByteArray state = commandParams.value(QByteArrayLiteral("state"));
	QByteArray productId;
	if (!m_signInControllerCompPtr->FindSignIn(state, productId)){
		return ShowMessage(imthttp::IProtocolEngine::SC_OK, QStringLiteral("Sign-in expired"), QStringLiteral("The sign-in took too long or was already finished. Start it again in the application."), request);
	}

	imtauth::IAccountSignInController::BrowserAccount account;
	const QByteArray browserKey = imtauth::ExternalHttp::ReadCookie(GetHeader(headers, "cookie"), GetCookieName(IsSecure()));
	if (m_signInControllerCompPtr->FindBrowserAccount(browserKey, account)){
		return ShowConfirmation(state, productId, account, request);
	}

	return ShowSignInForm(state, productId, QString(), QString(), request);
}


imthttp::ConstResponsePtr CAccountSignInServletComp::OnPost(
			const QByteArray& /*commandId*/,
			const imthttp::IRequest::CommandParams& /*commandParams*/,
			const HeadersMap& headers,
			const imthttp::CHttpRequest& request) const
{
	const QString signInUrl = m_signInControllerCompPtr->GetSignInUrl();
	if (signInUrl.isEmpty()){
		return ShowMessage(imthttp::IProtocolEngine::SC_NOT_FOUND, QStringLiteral("Not available"), QStringLiteral("The sign-in in the browser is not configured on this server."), request);
	}

	// Every browser names the origin of a form: another site can neither sign this browser in nor confirm a sign-in with it
	const QString origin = QString::fromUtf8(GetHeader(headers, "origin")).toLower();
	if (origin != imtauth::SignInPage::GetOrigin(QUrl(signInUrl))){
		SendWarningMessage(0, QStringLiteral("A form from '%1' was refused, the sign-in page is '%2'").arg(origin.left(200), signInUrl), s_logCategory);

		return ShowMessage(imthttp::IProtocolEngine::SC_FORBIDDEN, QStringLiteral("Invalid request"), QStringLiteral("The form was not sent from this server."), request);
	}

	const QByteArray body = request.GetBody();
	if (body.size() > s_maxBodySize){
		return ShowMessage(imthttp::IProtocolEngine::SC_PAYLOAD_TOO_LARGE, QStringLiteral("Invalid request"), QStringLiteral("The request is too large."), request);
	}

	const QMap<QByteArray, QByteArray> form = imtauth::COAuthAuthorizationServer::ParseForm(body);
	const QByteArray state = form.value("state");
	const QByteArray action = form.value("action");
	const QByteArray browserKey = imtauth::ExternalHttp::ReadCookie(GetHeader(headers, "cookie"), GetCookieName(IsSecure()));

	QByteArray productId;
	if (!m_signInControllerCompPtr->FindSignIn(state, productId)){
		return ShowMessage(imthttp::IProtocolEngine::SC_OK, QStringLiteral("Sign-in expired"), QStringLiteral("The sign-in took too long or was already finished. Start it again in the application."), request);
	}

	if (action == "cancel"){
		m_signInControllerCompPtr->CancelSignIn(state);

		return ShowMessage(imthttp::IProtocolEngine::SC_OK, QStringLiteral("Sign-in cancelled"), QStringLiteral("You can close this page."), request);
	}

	if (action == "other"){
		return ShowSignInForm(state, productId, QString(), QString(), request);
	}

	if (action == "continue"){
		QString message;
		const bool isSignedIn = m_signInControllerCompPtr->ContinueSignIn(state, browserKey, message);

		return ShowMessage(imthttp::IProtocolEngine::SC_OK, isSignedIn ? QStringLiteral("Signed in") : QStringLiteral("Sign-in failed"), message, request);
	}

	// The body as the request limit reads it: a hidden name would let a client guess passwords with the general limit only
	if (action != s_signInAction || !imtrest::CRateLimitedServletComp::IsSensitive(body, {s_signInAction})){
		return ShowMessage(imthttp::IProtocolEngine::SC_BAD_REQUEST, QStringLiteral("Invalid request"), QStringLiteral("The form is not complete."), request);
	}

	return SignIn(form, browserKey, request);
}


// private methods

imthttp::ConstResponsePtr CAccountSignInServletComp::SignIn(
			const QMap<QByteArray, QByteArray>& form,
			const QByteArray& browserKey,
			const imthttp::CHttpRequest& request) const
{
	const QByteArray state = form.value("state");
	const QString login = QString::fromUtf8(form.value("login")).trimmed();
	const QString password = QString::fromUtf8(form.value("password"));
	const QString code = QString::fromUtf8(form.value("code")).trimmed();

	QByteArray productId;
	m_signInControllerCompPtr->FindSignIn(state, productId);

	if (login.isEmpty() || password.isEmpty()){
		return ShowSignInForm(state, productId, login, QStringLiteral("Enter your user name and password."), request);
	}

	QJsonObject input;
	input["login"] = login;
	input["password"] = password;
	input["productId"] = QString::fromUtf8(productId);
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
				errorMessage);
	if (!errorMessage.isEmpty()){
		SendErrorMessage(0, QStringLiteral("The sign-in could not be checked: %1").arg(errorMessage), s_logCategory);
	}

	const QString requiredProvider = authorization.value("externalProviderRequired").toObject().value("name").toString();
	const QByteArray accessToken = authorization.value("token").toString().toUtf8();
	if (!isAnswered){
		// The message of the handler is the one the client shows (wrong password, locked account, ...)
		if (message.isEmpty()){
			message = QStringLiteral("The sign-in could not be checked. Try again later.");
		}
	}
	else if (!requiredProvider.isEmpty()){
		message = QStringLiteral("Your organization signs in with %1. Start the sign-in again in the application and choose it there.").arg(requiredProvider);
	}
	else if (authorization.value("accountDisabled").toBool()){
		message = QStringLiteral("The account is disabled.");
	}
	else if (authorization.value("mfaSetupRequired").toBool()){
		message = QStringLiteral("Your account needs a second factor. Sign in with your password in the application once to set it up.");
	}
	else if (authorization.value("mfaRequired").toBool()){
		message = QStringLiteral("Enter your password and the code from your authenticator app.");
	}
	else if (authorization.value("passwordExpired").toBool()){
		message = QStringLiteral("The password has expired. Change it in the application, then sign in again.");
	}
	else if (accessToken.isEmpty()){
		SendErrorMessage(0, QStringLiteral("The sign-in gave no session"), s_logCategory);
		message = QStringLiteral("The sign-in could not be checked. Try again later.");
	}

	if (!message.isEmpty()){
		return ShowSignInForm(state, productId, login, message, request);
	}

	QByteArray newBrowserKey = browserKey;
	const bool isSignedIn = m_signInControllerCompPtr->CompleteSignIn(state, accessToken, !code.isEmpty(), newBrowserKey, message);
	const QString page = imtauth::SignInPage::CreateMessagePage(isSignedIn ? QStringLiteral("Signed in") : QStringLiteral("Sign-in failed"), message);

	return CreatePage(imthttp::IProtocolEngine::SC_OK, page, request, &newBrowserKey);
}


imthttp::ConstResponsePtr CAccountSignInServletComp::ShowSignInForm(
			const QByteArray& state,
			const QByteArray& productId,
			const QString& login,
			const QString& message,
			const imthttp::CHttpRequest& request) const
{
	const QString messageHtml = message.isEmpty() ? QString() : QStringLiteral("<p class=\"error\">%1</p>").arg(message.toHtmlEscaped());

	const QString page = QStringLiteral(
				"<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
				"<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
				"<title>Sign in to %1</title>%2"
				"</head><body><main>"
				"<h1>Sign in to %1</h1>"
				"<p>Sign in only if you started this in %1 yourself.</p>"
				"%3"
				"<form method=\"post\" autocomplete=\"on\">"
				"<input type=\"hidden\" name=\"state\" value=\"%4\">"
				"<label for=\"login\">User name</label><input type=\"text\" id=\"login\" name=\"login\" value=\"%5\" autocomplete=\"username\" required>"
				"<label for=\"password\">Password</label><input type=\"password\" id=\"password\" name=\"password\" autocomplete=\"current-password\" required>"
				"<label for=\"code\">Code from your authenticator app, if two-factor authentication is on</label><input type=\"text\" id=\"code\" name=\"code\" autocomplete=\"one-time-code\" inputmode=\"numeric\">"
				"<div class=\"buttons\"><button type=\"submit\" name=\"action\" value=\"%6\" class=\"allow\">Sign in</button>"
				"<button type=\"submit\" name=\"action\" value=\"cancel\" formnovalidate>Cancel</button></div>"
				"</form></main></body></html>")
				.arg(GetProductName(productId).toHtmlEscaped(),
					imtauth::SignInPage::GetStyle(),
					messageHtml,
					QString::fromUtf8(state).toHtmlEscaped(),
					login.toHtmlEscaped(),
					QString::fromUtf8(s_signInAction));

	return CreatePage(imthttp::IProtocolEngine::SC_OK, page, request);
}


imthttp::ConstResponsePtr CAccountSignInServletComp::ShowConfirmation(
			const QByteArray& state,
			const QByteArray& productId,
			const imtauth::IAccountSignInController::BrowserAccount& account,
			const imthttp::CHttpRequest& request) const
{
	const QString accountName = account.name.isEmpty() || account.name == account.login
				? account.login
				: QStringLiteral("%1 (%2)").arg(account.name, account.login);

	const QString page = QStringLiteral(
				"<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
				"<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
				"<title>Sign in to %1</title>%2"
				"</head><body><main>"
				"<h1>Sign in to %1</h1>"
				"<p>You are signed in as <b>%3</b>.</p>"
				"<p>Continue only if you started this in %1 yourself: the application gets access with your account.</p>"
				"<form method=\"post\">"
				"<input type=\"hidden\" name=\"state\" value=\"%4\">"
				"<div class=\"buttons\"><button type=\"submit\" name=\"action\" value=\"continue\" class=\"allow\">Continue</button>"
				"<button type=\"submit\" name=\"action\" value=\"cancel\">Cancel</button></div>"
				"<button type=\"submit\" name=\"action\" value=\"other\" class=\"provider\">Use another account</button>"
				"</form></main></body></html>")
				.arg(GetProductName(productId).toHtmlEscaped(),
					imtauth::SignInPage::GetStyle(),
					accountName.toHtmlEscaped(),
					QString::fromUtf8(state).toHtmlEscaped());

	return CreatePage(imthttp::IProtocolEngine::SC_OK, page, request);
}


imthttp::ConstResponsePtr CAccountSignInServletComp::ShowMessage(int status, const QString& title, const QString& message, const imthttp::CHttpRequest& request) const
{
	return CreatePage(status, imtauth::SignInPage::CreateMessagePage(title, message), request);
}


imthttp::ConstResponsePtr CAccountSignInServletComp::CreatePage(
			int status,
			const QString& page,
			const imthttp::CHttpRequest& request,
			const QByteArray* browserKeyPtr) const
{
	imthttp::ConstResponsePtr retVal;
	retVal.SetPtr(request.GetProtocolEngine().CreateResponse(request, status, page.toUtf8(), s_contentType).PopInterfacePtr());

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
		return QString::fromUtf8(productId);
	}

	return m_applicationInfoCompPtr.IsValid()
				? m_applicationInfoCompPtr->GetApplicationAttribute(ibase::IApplicationInfo::AA_APPLICATION_NAME)
				: QString();
}


bool CAccountSignInServletComp::IsSecure() const
{
	return QUrl(m_signInControllerCompPtr->GetSignInUrl()).scheme() == QStringLiteral("https");
}


} // namespace imtauthgql


