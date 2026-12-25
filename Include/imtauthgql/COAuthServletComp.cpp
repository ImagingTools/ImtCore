// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/COAuthServletComp.h>


// Qt includes
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QScopeGuard>
#include <QtCore/QReadLocker>
#include <QtCore/QWriteLocker>

// ImtCore includes
#include <imtauth/IUserInfo.h>
#include <imtcrypt/CJsonWebSignature.h>
#include <imtauth/imtauth.h>
#include <imtbase/imtbase.h>
#include <imtgql/CGqlRequest.h>
#include <imtgql/CGqlRequestContextManager.h>
#include <imthttp/CHttpRequest.h>
#include <imthttp/CHttpResponse.h>
#include <imthttp/IProtocolEngine.h>
#include <imtservergql/imtservergql.h>


namespace imtauthgql
{


namespace
{


constexpr const char* s_logCategory = "OAuthServlet";
const QByteArray s_metadataPath = QByteArrayLiteral(".well-known/oauth-authorization-server");
const QByteArray s_openIdPath = QByteArrayLiteral(".well-known/openid-configuration");


QByteArray TrimPath(const QByteArray& commandId)
{
	QByteArray path = commandId;
	const int queryIndex = path.indexOf('?');
	if (queryIndex >= 0){
		path.truncate(queryIndex);
	}

	while (path.startsWith('/')){
		path.remove(0, 1);
	}

	while (path.endsWith('/')){
		path.chop(1);
	}

	return path;
}


int ToProtocolStatus(imtauth::COAuthAuthorizationServer::HttpStatus status)
{
	typedef imtauth::COAuthAuthorizationServer Server;

	switch (status){
	case Server::HS_OK:
		return imthttp::IProtocolEngine::SC_OK;
	case Server::HS_CREATED:
		return imthttp::IProtocolEngine::SC_CREATED;
	case Server::HS_FOUND:
		return imthttp::IProtocolEngine::SC_MOVED_TEMPORARILY;
	case Server::HS_BAD_REQUEST:
		return imthttp::IProtocolEngine::SC_BAD_REQUEST;
	case Server::HS_UNAUTHORIZED:
		return imthttp::IProtocolEngine::SC_UNAUTHORIZED;
	case Server::HS_FORBIDDEN:
		return imthttp::IProtocolEngine::SC_FORBIDDEN;
	case Server::HS_NOT_FOUND:
		return imthttp::IProtocolEngine::SC_NOT_FOUND;
	case Server::HS_METHOD_NOT_ALLOWED:
		return imthttp::IProtocolEngine::SC_METHOD_NOT_ALLOWED;
	case Server::HS_PAYLOAD_TOO_LARGE:
		return imthttp::IProtocolEngine::SC_PAYLOAD_TOO_LARGE;
	case Server::HS_TOO_MANY_REQUESTS:
		return imthttp::IProtocolEngine::SC_TOO_MANY_REQUESTS;
	default:
		return imthttp::IProtocolEngine::SC_INTERNAL_ERROR;
	}
}


} // anonymous namespace


// public methods

COAuthServletComp::Endpoint COAuthServletComp::GetEndpoint(const QByteArray& path, const QByteArray& applicationId)
{
	const QByteArray trimmed = TrimPath(path);

	// RFC 8414 inserts the path of the issuer after the well-known part; OpenID clients ask for their own document
	if (trimmed == s_metadataPath || trimmed.startsWith(s_metadataPath + '/') || trimmed == s_openIdPath){
		return E_METADATA;
	}

	if (applicationId.isEmpty()){
		return E_NONE;
	}

	const QByteArray prefix = applicationId + "/oauth/";
	if (!trimmed.startsWith(prefix)){
		return E_NONE;
	}

	const QByteArray name = trimmed.mid(prefix.size());
	if (name == "register"){
		return E_REGISTER;
	}

	if (name == "authorize"){
		return E_AUTHORIZE;
	}

	if (name == "token"){
		return E_TOKEN;
	}

	if (name == "revoke"){
		return E_REVOKE;
	}

	if (name == "jwks"){
		return E_JWKS;
	}

	if (name == "userinfo"){
		return E_USERINFO;
	}

	return E_NONE;
}


// reimplemented (imthttp::IRequestServlet)

bool COAuthServletComp::IsCommandSupported(const QByteArray& commandId) const
{
	if (IsEnabled() && GetEndpoint(commandId, GetApplicationId()) != E_NONE){
		return true;
	}

	return BaseClass::IsCommandSupported(commandId);
}


// reimplemented (imtauth::IOAuthUserAuthenticator)

imtauth::IOAuthUserAuthenticator::AuthenticationResult COAuthServletComp::Authenticate(
			const QString& login,
			const QString& password,
			const QString& secondFactorCode,
			const QByteArray& productId,
			bool isSystemUseNotificationAccepted) const
{
	AuthenticationResult result;

	QJsonObject authorizationInput;
	authorizationInput["login"] = login;
	authorizationInput["password"] = password;
	authorizationInput["productId"] = QString::fromUtf8(productId);
	authorizationInput["systemUseNotificationAccepted"] = isSystemUseNotificationAccepted;
	if (!secondFactorCode.isEmpty()){
		authorizationInput["mfaCode"] = secondFactorCode;
	}

	QJsonObject variables;
	variables["input"] = authorizationInput;

	QJsonObject authorization;
	QString message;
	if (!ExecuteGql("query OAuthSignIn($input: AuthorizationInput) { Authorization(input: $input) { userId username token passwordExpired accountDisabled mfaRequired mfaSetupRequired externalProviderRequired { id name } } }", variables, QByteArray(), authorization, message)){
		// The handler refused the credentials (wrong, locked, ...); its message is the one of the sign-in of the client
		result.status = message.isEmpty() ? AS_FAILED : AS_REFUSED;
		result.message = message;

		return result;
	}

	// The organization of the user signs in with its provider only
	const QString requiredProvider = authorization.value("externalProviderRequired").toObject().value("name").toString();
	if (!requiredProvider.isEmpty()){
		result.status = AS_REFUSED;
		result.message = QStringLiteral("Your organization signs in with %1. Use the button \"Sign in with %1\".").arg(requiredProvider);

		return result;
	}

	return ReadSignedInUser(authorization, productId, QStringLiteral("Enter your user name, your password and the code from your authenticator app."));
}


QList<imtauth::IOAuthUserAuthenticator::ExternalProvider> COAuthServletComp::GetExternalProviders() const
{
	QList<ExternalProvider> retVal;
	if (!*m_externalSignInEnabledAttrPtr){
		return retVal;
	}

	QJsonObject data;
	QString message;
	if (!ExecuteGql("query OAuthExternalProviders { GetExternalLoginProviders { providers { id name } } }", QJsonObject(), QByteArray(), data, message)){
		SendWarningMessage(0, QStringLiteral("OAuth: the external providers could not be read"), s_logCategory);

		return retVal;
	}

	for (const QJsonValue& value : data.value("providers").toArray()){
		ExternalProvider provider;
		provider.id = value.toObject().value("id").toString().toUtf8();
		provider.name = value.toObject().value("name").toString();
		if (!provider.id.isEmpty()){
			retVal.append(provider);
		}
	}

	return retVal;
}


bool COAuthServletComp::BeginExternalSignIn(
			const QByteArray& providerId,
			const QByteArray& productId,
			bool isSystemUseNotificationAccepted,
			QByteArray& loginId,
			QString& authorizationUrl,
			QString& message) const
{
	loginId.clear();
	authorizationUrl.clear();
	message.clear();

	if (!*m_externalSignInEnabledAttrPtr){
		return false;
	}

	QJsonObject input;
	input["providerId"] = QString::fromUtf8(providerId);
	input["productId"] = QString::fromUtf8(productId);
	input["link"] = false;
	input["systemUseNotificationAccepted"] = isSystemUseNotificationAccepted;

	QJsonObject variables;
	variables["input"] = input;

	QJsonObject data;
	if (!ExecuteGql("mutation OAuthBeginExternalSignIn($input: BeginExternalLoginInput) { BeginExternalLogin(input: $input) { loginId authorizationUrl message } }", variables, QByteArray(), data, message)){
		return false;
	}

	loginId = data.value("loginId").toString().toUtf8();
	authorizationUrl = data.value("authorizationUrl").toString();
	if (loginId.isEmpty() || authorizationUrl.isEmpty()){
		message = data.value("message").toString().left(300);

		return false;
	}

	return true;
}


imtauth::IOAuthUserAuthenticator::AuthenticationResult COAuthServletComp::CompleteExternalSignIn(
			const QByteArray& loginId,
			const QString& secondFactorCode,
			const QByteArray& productId,
			const QByteArray& browserKey) const
{
	AuthenticationResult result;
	if (!*m_externalSignInEnabledAttrPtr){
		return result;
	}

	QJsonObject input;
	input["loginId"] = QString::fromUtf8(loginId);
	if (!secondFactorCode.isEmpty()){
		input["mfaCode"] = secondFactorCode;
	}

	// Always sent, also empty: the sign-in is finished only for the browser that went through the provider
	input["browserKey"] = QString::fromLatin1(browserKey);

	QJsonObject variables;
	variables["input"] = input;

	QJsonObject data;
	QString message;
	if (!ExecuteGql("mutation OAuthCompleteExternalSignIn($input: ExternalLoginInput) { CompleteExternalLogin(input: $input) { status message authorization { userId username token passwordExpired accountDisabled mfaRequired mfaSetupRequired } } }", variables, QByteArray(), data, message)){
		result.status = message.isEmpty() ? AS_FAILED : AS_REFUSED;
		result.message = message;

		return result;
	}

	const QString status = data.value("status").toString();
	result.message = data.value("message").toString().left(300);
	if (status == QStringLiteral("Pending")){
		result.status = AS_PENDING;

		return result;
	}

	if (status == QStringLiteral("MfaRequired")){
		result.status = AS_SECOND_FACTOR_REQUIRED;
		if (result.message.isEmpty()){
			result.message = QStringLiteral("Enter the code from your authenticator app.");
		}

		return result;
	}

	if (status != QStringLiteral("SignedIn")){
		// Failed, MfaSetupRequired or a link, which this page does not start
		result.status = AS_REFUSED;
		if (status == QStringLiteral("MfaSetupRequired") && result.message.isEmpty()){
			result.message = QStringLiteral("Set up two-factor authentication in the application first, then connect again.");
		}

		return result;
	}

	result = ReadSignedInUser(data.value("authorization").toObject(), productId, QStringLiteral("Enter the code from your authenticator app."));

	return result;
}


imtauth::IOAuthUserAuthenticator::AuthenticationResult COAuthServletComp::ReadSignedInUser(
			const QJsonObject& authorization,
			const QByteArray& productId,
			const QString& secondFactorMessage) const
{
	AuthenticationResult result;
	QString message;

	// A switch of the organization replaces the session, the last one is closed
	QByteArray sessionToken = authorization.value("token").toString().toUtf8();

	// The session of the sign-in is closed in any case
	auto logout = qScopeGuard([this, &sessionToken](){
		if (!sessionToken.isEmpty()){
			QJsonObject logoutInput;
			logoutInput["accessToken"] = QString::fromUtf8(sessionToken);

			QJsonObject logoutVariables;
			logoutVariables["input"] = logoutInput;

			QJsonObject logoutData;
			QString logoutMessage;
			ExecuteGql("mutation OAuthSignOut($input: TokenInput) { Logout(input: $input) { ok } }", logoutVariables, sessionToken, logoutData, logoutMessage);
		}
	});

	if (authorization.value("accountDisabled").toBool()){
		result.status = AS_REFUSED;
		result.message = QStringLiteral("The account is disabled.");

		return result;
	}

	if (authorization.value("mfaSetupRequired").toBool()){
		result.status = AS_REFUSED;
		result.message = QStringLiteral("Set up two-factor authentication in the application first, then connect again.");

		return result;
	}

	if (authorization.value("mfaRequired").toBool()){
		result.status = AS_SECOND_FACTOR_REQUIRED;
		result.message = secondFactorMessage;

		return result;
	}

	if (authorization.value("passwordExpired").toBool()){
		result.status = AS_REFUSED;
		result.message = QStringLiteral("The password has expired. Change it in the application, then connect again.");

		return result;
	}

	result.userId = authorization.value("userId").toString().toUtf8();
	if (result.userId.isEmpty() || sessionToken.isEmpty()){
		SendErrorMessage(0, QStringLiteral("OAuth: the sign-in gave no user or session"), s_logCategory);

		return result;
	}

	result.login = authorization.value("username").toString();
	ReadUserClaims(sessionToken, result);

	// Without an organization the session holds the permissions outside of any; those of an organization the user is an active member of are read in it
	Organization outside;
	if (!ReadUserPermissions(sessionToken, productId, outside.permissions)){
		result.userId.clear();

		return result;
	}
	result.organizations.append(outside);

	QJsonObject membershipsInput;
	membershipsInput["userId"] = QString::fromUtf8(result.userId);

	QJsonObject membershipsVariables;
	membershipsVariables["input"] = membershipsInput;

	QJsonObject memberships;
	if (!ExecuteGql("query OAuthMemberships($input: GetMembershipsByUserInput) { GetMembershipsByUser(input: $input) { membershipIds errorMessage } }", membershipsVariables, sessionToken, memberships, message) ||
				!memberships.value("errorMessage").toString().isEmpty()){
		SendErrorMessage(0, QStringLiteral("OAuth: the organizations of the user could not be read"), s_logCategory);
		result.userId.clear();

		return result;
	}

	QList<QByteArray> tenantIds;
	for (const QJsonValue& membershipId: memberships.value("membershipIds").toArray()){
		QJsonObject membershipInput;
		membershipInput["membershipId"] = membershipId.toString();

		QJsonObject membershipVariables;
		membershipVariables["input"] = membershipInput;

		QJsonObject membershipData;
		if (!ExecuteGql("query OAuthMembership($input: GetMembershipInput) { GetMembership(input: $input) { membership { tenantId isActive } errorMessage } }", membershipVariables, sessionToken, membershipData, message) ||
					!membershipData.value("errorMessage").toString().isEmpty()){
			SendErrorMessage(0, QStringLiteral("OAuth: the organizations of the user could not be read"), s_logCategory);
			result.userId.clear();

			return result;
		}

		const QJsonObject membership = membershipData.value("membership").toObject();
		const QByteArray tenantId = membership.value("tenantId").toString().toUtf8();
		if (membership.value("isActive").toBool() && !tenantId.isEmpty() && !tenantIds.contains(tenantId)){
			tenantIds.append(tenantId);
		}
	}

	for (const QByteArray& tenantId: std::as_const(tenantIds)){
		QJsonObject selectInput;
		selectInput["tenantId"] = QString::fromUtf8(tenantId);

		QJsonObject selectVariables;
		selectVariables["input"] = selectInput;

		QJsonObject selection;
		if (!ExecuteGql("mutation OAuthSelectOrganization($input: SelectTenantInput) { SelectTenant(input: $input) { ok userSession { accessToken } errorMessage } }", selectVariables, sessionToken, selection, message)){
			SendErrorMessage(0, QStringLiteral("OAuth: the organization '%1' of the user could not be selected").arg(QString::fromUtf8(tenantId)), s_logCategory);
			result.userId.clear();

			return result;
		}

		const QByteArray tenantSessionToken = selection.value("userSession").toObject().value("accessToken").toString().toUtf8();
		if (!selection.value("ok").toBool() || tenantSessionToken.isEmpty()){
			// The organization is not open to the user in this application (disabled, not licensed, ...): it gives no permissions
			continue;
		}

		// The server closed the previous session
		sessionToken = tenantSessionToken;

		// Each organization keeps its own permissions: a token works in one of them only
		Organization organization;
		organization.tenantId = tenantId;
		if (!ReadUserPermissions(sessionToken, productId, organization.permissions)){
			result.userId.clear();
			result.organizations.clear();

			return result;
		}
		organization.name = ReadTenantName(sessionToken, tenantId);
		result.organizations.append(organization);
	}

	result.status = AS_OK;

	return result;
}


QString COAuthServletComp::ReadTenantName(const QByteArray& sessionToken, const QByteArray& tenantId) const
{
	QJsonObject tenantInput;
	tenantInput["tenantId"] = QString::fromUtf8(tenantId);

	QJsonObject tenantVariables;
	tenantVariables["input"] = tenantInput;

	QJsonObject tenantData;
	QString message;
	if (ExecuteGql("query OAuthOrganization($input: GetTenantInput) { GetTenant(input: $input) { tenant { name } errorMessage } }", tenantVariables, sessionToken, tenantData, message)
				&& tenantData.value("errorMessage").toString().isEmpty()){
		const QString name = tenantData.value("tenant").toObject().value("name").toString().trimmed();
		if (!name.isEmpty()){
			return name;
		}
	}

	// The name is only shown: the ID still tells the user which organization it is
	SendWarningMessage(0, QStringLiteral("OAuth: the name of the organization '%1' could not be read").arg(QString::fromUtf8(tenantId)), s_logCategory);

	return QString::fromUtf8(tenantId);
}


void COAuthServletComp::ReadUserClaims(const QByteArray& sessionToken, AuthenticationResult& result) const
{
	if (!m_gqlContextCreatorCompPtr.IsValid()){
		return;
	}

	auto cleanup = qScopeGuard([](){
		imtgql::CGqlRequestContextManager::Clear();
	});

	imtgql::IGqlContext::Headers contextHeaders;
	contextHeaders.insert(imtbase::s_authenticationTokenHeaderId, sessionToken);
	contextHeaders.insert(imtbase::s_productIdHeaderId, GetApplicationId());

	imtgql::IGqlContextCreator::ContextCreationError contextError;
	const imtgql::IGqlContextUniquePtr gqlContextPtr = m_gqlContextCreatorCompPtr->CreateGqlContext(contextHeaders, contextError);
	const imtauth::IUserInfo* userInfoPtr = gqlContextPtr.IsValid() ? gqlContextPtr->GetUserInfo() : nullptr;
	if (userInfoPtr == nullptr){
		return;
	}

	result.name = userInfoPtr->GetName();
	result.email = userInfoPtr->GetMail();
}


bool COAuthServletComp::ReadUserPermissions(const QByteArray& sessionToken, const QByteArray& productId, QByteArrayList& permissions) const
{
	QJsonObject permissionsInput;
	permissionsInput["productId"] = QString::fromUtf8(productId);

	QJsonObject permissionsVariables;
	permissionsVariables["input"] = permissionsInput;

	QJsonObject permissionTree;
	QString message;
	if (!ExecuteGql("query OAuthPermissions($input: GetUserPermissionsInput) { GetUserPermissions(input: $input) { groups { entries { permissionId } } errorMessage } }", permissionsVariables, sessionToken, permissionTree, message) ||
				!permissionTree.value("errorMessage").toString().isEmpty()){
		SendErrorMessage(0, QStringLiteral("OAuth: the permissions of the user could not be read"), s_logCategory);

		return false;
	}

	for (const QJsonValue& group: permissionTree.value("groups").toArray()){
		for (const QJsonValue& entry: group.toObject().value("entries").toArray()){
			const QByteArray permissionId = entry.toObject().value("permissionId").toString().toUtf8();
			if (!permissionId.isEmpty() && !permissions.contains(permissionId)){
				permissions.append(permissionId);
			}
		}
	}

	return true;
}


bool COAuthServletComp::GetSystemUseNotification(SystemUseNotification& notification) const
{
	notification = SystemUseNotification();

	QJsonObject data;
	QString message;
	if (!ExecuteGql("query OAuthSystemUseNotification { GetSystemUseNotification { enabled text acknowledgmentRequired } }", QJsonObject(), QByteArray(), data, message)){
		SendErrorMessage(0, QStringLiteral("OAuth: the system use notification could not be read"), s_logCategory);

		return false;
	}

	if (data.value("enabled").toBool()){
		notification.text = data.value("text").toString().trimmed();
		notification.isAcknowledgmentRequired = !notification.text.isEmpty() && data.value("acknowledgmentRequired").toBool();
	}

	return true;
}


bool COAuthServletComp::CanManageClients(const QByteArray& accessToken) const
{
	if (accessToken.isEmpty() || !m_gqlContextCreatorCompPtr.IsValid()){
		return false;
	}

	auto cleanup = qScopeGuard([](){
		imtgql::CGqlRequestContextManager::Clear();
	});

	imtgql::IGqlContext::Headers contextHeaders;
	contextHeaders.insert(imtbase::s_authenticationTokenHeaderId, accessToken);
	contextHeaders.insert(imtbase::s_productIdHeaderId, GetApplicationId());

	imtgql::IGqlContextCreator::ContextCreationError contextError;
	const imtgql::IGqlContextUniquePtr gqlContextPtr = m_gqlContextCreatorCompPtr->CreateGqlContext(contextHeaders, contextError);
	if (!gqlContextPtr.IsValid() || gqlContextPtr->GetUserId().isEmpty()){
		return false;
	}

	const imtauth::IUserInfo* userInfoPtr = gqlContextPtr->GetUserInfo();
	if (userInfoPtr == nullptr){
		return false;
	}

	if (userInfoPtr->IsAdmin()){
		return true;
	}

	const QByteArray permission = *m_clientManagementPermissionAttrPtr;
	const QByteArrayList heldPermissions = imtauth::CollectHeldPermissions(
				imtservergql::GetUserPermissions(*gqlContextPtr),
				gqlContextPtr->GetOrganizationPermissions(),
				{permission});

	return !permission.isEmpty() && imtauth::HasPermission(heldPermissions, permission);
}


// protected methods

// reimplemented (imtrest::CHttpServletCompBase)

imthttp::ConstResponsePtr COAuthServletComp::OnGet(
			const QByteArray& commandId,
			const imthttp::IRequest::CommandParams& /*commandParams*/,
			const HeadersMap& headers,
			const imthttp::CHttpRequest& request) const
{
	return HandleRequest("GET", commandId, headers, request);
}


imthttp::ConstResponsePtr COAuthServletComp::OnPost(
			const QByteArray& commandId,
			const imthttp::IRequest::CommandParams& /*commandParams*/,
			const HeadersMap& headers,
			const imthttp::CHttpRequest& request) const
{
	return HandleRequest("POST", commandId, headers, request);
}


// reimplemented (icomp::CComponentBase)

void COAuthServletComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	// Without a key in the settings the ID tokens are signed with a key of this run; clients take the new one from jwks_uri
	const bool hasSigningKey = m_idTokenSigningKeyParamCompPtr.IsValid() && !m_idTokenSigningKeyParamCompPtr->GetText().trimmed().isEmpty();
	if (*m_openIdConnectAttrPtr && !hasSigningKey){
		m_generatedSigningKey = imtcrypt::CJsonWebSignature::GenerateRsaPrivateKey(2048);
		if (m_generatedSigningKey.isEmpty()){
			SendErrorMessage(0, QStringLiteral("OAuth: the signing key of the ID tokens could not be created, OpenID Connect is off"), s_logCategory);
		}
	}

	{
		QWriteLocker locker(&m_settingsLock);

		m_server.SetSettings(CreateSettings());
		m_server.SetLogPtr(GetLogPtr());
		m_server.SetTokenManager(m_tokenManagerCompPtr.GetPtr());
		m_server.SetClientCollection(m_clientCollectionCompPtr.GetPtr());
		m_server.SetGrantCollection(m_grantCollectionCompPtr.GetPtr());
		m_server.SetUserAuthenticator(this);
	}

	if (m_resourceUrlsAttrPtr.GetCount() != m_resourceProductIdsAttrPtr.GetCount()){
		SendWarningMessage(0, QStringLiteral("OAuth: ResourceUrls and ResourceProductIds differ in length; the extra entries are ignored"), s_logCategory);
	}
}


// private methods

imthttp::ConstResponsePtr COAuthServletComp::HandleRequest(const QByteArray& method, const QByteArray& commandId, const HeadersMap& headers, const imthttp::CHttpRequest& request) const
{
	typedef imtauth::COAuthAuthorizationServer Server;

	UpdateSettings();

	QReadLocker locker(&m_settingsLock);

	const Endpoint endpoint = IsEnabled() ? GetEndpoint(commandId, GetApplicationId()) : E_NONE;
	if (endpoint == E_NONE){
		Server::HttpResponse notFound;
		notFound.status = Server::HS_NOT_FOUND;

		return SendResponse(notFound, request);
	}

	Server::HttpRequest serverRequest;
	serverRequest.method = method;
	serverRequest.body = request.GetBody();
	for (auto iterator = headers.cbegin(); iterator != headers.cend(); ++iterator){
		serverRequest.headers.insert(iterator.key().toLower(), iterator.value());
	}

	// The query as sent, decoded once
	serverRequest.query = Server::ParseForm(request.GetUrl().query(QUrl::FullyEncoded).toUtf8());

	switch (endpoint){
	case E_METADATA:
		if (method != "GET"){
			Server::HttpResponse notAllowed;
			notAllowed.status = Server::HS_METHOD_NOT_ALLOWED;

			return SendResponse(notAllowed, request);
		}

		return SendResponse(m_server.HandleMetadata(), request);
	case E_REGISTER:
		return SendResponse(m_server.HandleRegister(serverRequest), request);
	case E_AUTHORIZE:
		return SendResponse(m_server.HandleAuthorize(serverRequest), request);
	case E_TOKEN:
		return SendResponse(m_server.HandleToken(serverRequest), request);
	case E_REVOKE:
		return SendResponse(m_server.HandleRevoke(serverRequest), request);
	case E_JWKS:
		if (method != "GET"){
			Server::HttpResponse notAllowed;
			notAllowed.status = Server::HS_METHOD_NOT_ALLOWED;

			return SendResponse(notAllowed, request);
		}

		return SendResponse(m_server.HandleJwks(), request);
	case E_USERINFO:
		return SendResponse(m_server.HandleUserInfo(serverRequest), request);
	default:
		break;
	}

	Server::HttpResponse notFound;
	notFound.status = Server::HS_NOT_FOUND;

	return SendResponse(notFound, request);
}


imthttp::ConstResponsePtr COAuthServletComp::SendResponse(const imtauth::COAuthAuthorizationServer::HttpResponse& response, const imthttp::IRequest& request) const
{
	const QByteArray contentType = response.contentType.isEmpty() ? QByteArrayLiteral("text/plain; charset=utf-8") : response.contentType;

	imthttp::ConstResponsePtr responsePtr(request.GetProtocolEngine().CreateResponse(request, ToProtocolStatus(response.status), response.body, contentType).PopInterfacePtr());

	imthttp::CHttpResponse* httpResponsePtr = dynamic_cast<imthttp::CHttpResponse*>(const_cast<imthttp::IResponse*>(responsePtr.GetPtr()));
	if (httpResponsePtr != nullptr){
		imthttp::IResponse::Headers responseHeaders = httpResponsePtr->GetHeaders();
		for (auto iterator = response.headers.cbegin(); iterator != response.headers.cend(); ++iterator){
			responseHeaders.insert(iterator.key(), iterator.value());
		}

		httpResponsePtr->SetHeaders(responseHeaders);
	}
	else if (!response.headers.isEmpty()){
		SendErrorMessage(0, QStringLiteral("OAuth: the headers of the response could not be set"), s_logCategory);
	}

	return responsePtr;
}


QByteArray COAuthServletComp::GetApplicationId() const
{
	if (!m_applicationInfoCompPtr.IsValid()){
		return QByteArray();
	}

	return m_applicationInfoCompPtr->GetApplicationAttribute(ibase::IApplicationInfo::AA_APPLICATION_ID).toUtf8();
}


QString COAuthServletComp::GetIssuerUrl() const
{
	QString retVal = m_issuerUrlParamCompPtr.IsValid() ? m_issuerUrlParamCompPtr->GetText().trimmed() : QString();
	if (retVal.isEmpty()){
		retVal = (*m_issuerUrlAttrPtr).trimmed();
	}

	while (retVal.endsWith(QLatin1Char('/'))){
		retVal.chop(1);
	}

	return retVal;
}


bool COAuthServletComp::IsEnabled() const
{
	return !GetIssuerUrl().isEmpty() && m_tokenManagerCompPtr.IsValid() && m_clientCollectionCompPtr.IsValid() && m_grantCollectionCompPtr.IsValid();
}


imtauth::COAuthAuthorizationServer::Settings COAuthServletComp::CreateSettings() const
{
	imtauth::COAuthAuthorizationServer::Settings settings;
	settings.issuerUrl = GetIssuerUrl();

	const QByteArray applicationId = GetApplicationId();
	settings.endpointPath = QStringLiteral("/%1/oauth").arg(QString::fromUtf8(applicationId));
	settings.defaultProductId = applicationId;
	settings.defaultResourceUrl = (*m_defaultResourceUrlAttrPtr).isEmpty()
				? QStringLiteral("%1/%2/mcp").arg(settings.issuerUrl, QString::fromUtf8(applicationId))
				: *m_defaultResourceUrlAttrPtr;

	const int resourceCount = qMin(m_resourceUrlsAttrPtr.GetCount(), m_resourceProductIdsAttrPtr.GetCount());
	for (int index = 0; index < resourceCount; ++index){
		settings.resourceProducts.insert(m_resourceUrlsAttrPtr[index], m_resourceProductIdsAttrPtr[index]);
	}

	if (m_applicationInfoCompPtr.IsValid()){
		settings.productNames.insert(applicationId, m_applicationInfoCompPtr->GetApplicationAttribute(ibase::IApplicationInfo::AA_APPLICATION_NAME));
	}

	settings.accessTokenLifetime = qMax(60, *m_accessTokenLifetimeAttrPtr);
	settings.refreshTokenIdleLifetime = qMax(1, *m_refreshTokenIdleLifetimeAttrPtr) * 24 * 3600;
	settings.refreshTokenMaxLifetime = qMax(1, *m_refreshTokenMaxLifetimeAttrPtr) * 24 * 3600;
	settings.isDynamicRegistrationEnabled = m_dynamicRegistrationParamCompPtr.IsValid() ? m_dynamicRegistrationParamCompPtr->IsEnabled() : *m_dynamicRegistrationAttrPtr;
	settings.maxRegistrationsPerHour = *m_maxRegistrationsPerHourAttrPtr;
	if (m_allowedRedirectHostsAttrPtr.GetCount() > 0){
		settings.allowedRedirectHosts.clear();
		for (int index = 0; index < m_allowedRedirectHostsAttrPtr.GetCount(); ++index){
			settings.allowedRedirectHosts.append(m_allowedRedirectHostsAttrPtr[index]);
		}
	}

	if (*m_openIdConnectAttrPtr){
		const QByteArray configuredKey = m_idTokenSigningKeyParamCompPtr.IsValid() ? m_idTokenSigningKeyParamCompPtr->GetText().trimmed().toUtf8() : QByteArray();
		settings.idTokenSigningKey = configuredKey.isEmpty() ? m_generatedSigningKey : configuredKey;
	}

	return settings;
}


void COAuthServletComp::UpdateSettings() const
{
	const imtauth::COAuthAuthorizationServer::Settings settings = CreateSettings();

	{
		QReadLocker locker(&m_settingsLock);

		const imtauth::COAuthAuthorizationServer::Settings& current = m_server.GetSettings();
		if (current.issuerUrl == settings.issuerUrl && current.isDynamicRegistrationEnabled == settings.isDynamicRegistrationEnabled
					&& current.idTokenSigningKey == settings.idTokenSigningKey){
			return;
		}
	}

	QWriteLocker locker(&m_settingsLock);

	m_server.SetSettings(settings);
}


bool COAuthServletComp::ExecuteGql(
			const QByteArray& query,
			const QJsonObject& variables,
			const QByteArray& accessToken,
			QJsonObject& data,
			QString& message) const
{
	data = QJsonObject();
	message.clear();

	if (!m_gqlContextCreatorCompPtr.IsValid()){
		return false;
	}

	// The context of the user of this request must not stay on the thread
	auto cleanup = qScopeGuard([](){
		imtgql::CGqlRequestContextManager::Clear();
	});

	QJsonObject body;
	body["query"] = QString::fromUtf8(query);
	body["variables"] = variables;

	imtgql::CGqlRequest request;
	qsizetype errorPosition = -1;
	if (!request.ParseQuery(QJsonDocument(body).toJson(QJsonDocument::Compact), errorPosition)){
		SendErrorMessage(0, QStringLiteral("OAuth: an internal request could not be parsed"), s_logCategory);

		return false;
	}

	imtgql::IGqlContext::Headers contextHeaders;
	if (!accessToken.isEmpty()){
		contextHeaders.insert(imtbase::s_authenticationTokenHeaderId, accessToken);
	}

	contextHeaders.insert(imtbase::s_productIdHeaderId, GetApplicationId());

	imtgql::IGqlContextCreator::ContextCreationError contextError;
	imtgql::IGqlContextUniquePtr gqlContextPtr = m_gqlContextCreatorCompPtr->CreateGqlContext(contextHeaders, contextError);
	if (!gqlContextPtr.IsValid()){
		return false;
	}

	request.SetGqlContext(imtgql::IGqlContextSharedPtr(std::move(gqlContextPtr)));

	const QByteArray commandId = request.GetCommandId();
	for (int index = 0; index < m_requestHandlersCompPtr.GetCount(); ++index){
		const imtgql::IGqlRequestHandler* handlerPtr = m_requestHandlersCompPtr[index];
		if (handlerPtr == nullptr || !handlerPtr->IsRequestSupported(request)){
			continue;
		}

		QString handlerError;
		const QJsonObject response = handlerPtr->CreateResponse(request, handlerError);
		const QJsonArray errors = response.value("errors").toArray();
		if (response.isEmpty() || !errors.isEmpty()){
			message = errors.isEmpty() ? handlerError : errors.first().toObject().value("message").toString();
			message = message.left(300);

			return false;
		}

		QJsonObject payload = response.contains("data") ? response.value("data").toObject() : response;
		const QString commandKey = QString::fromUtf8(commandId);
		if (payload.value(commandKey).isObject()){
			payload = payload.value(commandKey).toObject();
		}

		data = payload;

		return true;
	}

	SendErrorMessage(0, QStringLiteral("OAuth: no handler for the command '%1'").arg(QString::fromUtf8(commandId)), s_logCategory);

	return false;
}


} // namespace imtauthgql


