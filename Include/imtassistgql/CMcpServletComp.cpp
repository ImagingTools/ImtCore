// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtassistgql/CMcpServletComp.h>


// Qt includes
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonParseError>
#include <QtCore/QScopeGuard>
#include <QtCore/QUuid>

// ACF includes
#include <ibase/IApplicationInfo.h>

// ImtCore includes
#include <imtauth/IUserInfo.h>
#include <imtauth/imtauth.h>
#include <imtbase/imtbase.h>
#include <imtgql/CGqlRequestContextManager.h>
#include <imtrest/CHttpRequest.h>
#include <imtrest/CHttpResponse.h>
#include <imtrest/IProtocolEngine.h>
#include <imtservergql/imtservergql.h>
#include <imtassist/CMcpProtocol.h>


namespace imtassistgql
{


namespace
{


const QByteArray s_jsonContentType = QByteArrayLiteral("application/json; charset=utf-8");


QByteArray ToJson(const QJsonObject& object)
{
	return QJsonDocument(object).toJson(QJsonDocument::Compact);
}


} // namespace


CMcpServletComp::CMcpServletComp()
{
}


// reimplemented (imtrest::IRequestServlet)

bool CMcpServletComp::IsCommandSupported(const QByteArray& commandId) const
{
	if (m_applicationInfoCompPtr.IsValid()){
		const QString applicationId = m_applicationInfoCompPtr->GetApplicationAttribute(ibase::IApplicationInfo::AA_APPLICATION_ID);
		QByteArray path = commandId;
		while (path.startsWith('/')){
			path.remove(0, 1);
		}

		while (path.endsWith('/')){
			path.chop(1);
		}

		if (path == (applicationId + QStringLiteral("/mcp")).toUtf8()){
			return true;
		}
	}

	if (IsOAuthDiscoveryEnabled()){
		QByteArray path = commandId;
		while (path.startsWith('/')){
			path.remove(0, 1);
		}

		while (path.endsWith('/')){
			path.chop(1);
		}

		if (path == imtassist::CMcpProtocol::GetResourceMetadataPath(GetResourceUrl())){
			return true;
		}
	}

	return BaseClass::IsCommandSupported(commandId);
}


// protected methods

// reimplemented (imtrest::CHttpServletCompBase)

imtrest::ConstResponsePtr CMcpServletComp::OnPost(
			const QByteArray& /*commandId*/,
			const imtrest::IRequest::CommandParams& /*commandParams*/,
			const HeadersMap& headers,
			const imtrest::CHttpRequest& request) const
{
	// The context of the user of this request must not stay on the thread
	auto cleanup = qScopeGuard([](){
		imtgql::CGqlRequestContextManager::Clear();
	});

	if (!IsOriginAllowed(headers)){
		return CreateResponse(imtrest::IProtocolEngine::SC_FORBIDDEN, ToJson(imtassist::CMcpProtocol::CreateError(QJsonValue::Null, imtassist::CMcpProtocol::EC_INVALID_REQUEST, QStringLiteral("Origin not allowed"))), request);
	}

	const QByteArray protocolVersion = headers.value(QByteArrayLiteral("mcp-protocol-version"));
	if (!protocolVersion.isEmpty() && !imtassist::CMcpProtocol::GetSupportedVersions().contains(QString::fromUtf8(protocolVersion))){
		return CreateResponse(imtrest::IProtocolEngine::SC_BAD_REQUEST, ToJson(imtassist::CMcpProtocol::CreateError(QJsonValue::Null, imtassist::CMcpProtocol::EC_INVALID_REQUEST, QStringLiteral("Unsupported protocol version"))), request);
	}

	const QByteArray body = request.GetBody();
	if (body.size() > *m_maxRequestSizeAttrPtr){
		return CreateResponse(imtrest::IProtocolEngine::SC_PAYLOAD_TOO_LARGE, ToJson(imtassist::CMcpProtocol::CreateError(QJsonValue::Null, imtassist::CMcpProtocol::EC_INVALID_REQUEST, QStringLiteral("Request too large"))), request);
	}

	// The user first: an unauthenticated caller learns nothing, not even whether its message is valid
	const QByteArray token = imtassist::CMcpProtocol::GetAccessToken(headers.value(imtbase::s_authenticationTokenHeaderId), headers.value(QByteArrayLiteral("authorization")));
	if (token.isEmpty() || !m_gqlContextCreatorCompPtr.IsValid()){
		return CreateUnauthorizedResponse(false, request);
	}

	imtgql::IGqlContext::Headers contextHeaders;
	contextHeaders.insert(imtbase::s_authenticationTokenHeaderId, token);
	if (headers.contains(imtbase::s_languageIdHeaderId.toLower())){
		contextHeaders.insert(imtbase::s_languageIdHeaderId, headers.value(imtbase::s_languageIdHeaderId.toLower()));
	}

	imtgql::IGqlContextCreator::ContextCreationError contextError;
	imtgql::IGqlContextUniquePtr gqlContextPtr = m_gqlContextCreatorCompPtr->CreateGqlContext(contextHeaders, contextError);
	if (!gqlContextPtr.IsValid() || gqlContextPtr->GetUserId().isEmpty()){
		if (contextError.status == imtgql::IGqlContextCreator::CCS_FORBIDDEN){
			return CreateResponse(imtrest::IProtocolEngine::SC_FORBIDDEN, QByteArray(), request);
		}

		if (contextError.status == imtgql::IGqlContextCreator::CCS_INTERNAL_ERROR){
			SendErrorMessage(0, QStringLiteral("MCP: the context of the request could not be created"), "McpServlet");

			return CreateResponse(imtrest::IProtocolEngine::SC_INTERNAL_ERROR, QByteArray(), request);
		}

		return CreateUnauthorizedResponse(true, request);
	}

	if (!HoldsPermission(*gqlContextPtr)){
		return CreateResponse(imtrest::IProtocolEngine::SC_FORBIDDEN, ToJson(imtassist::CMcpProtocol::CreateError(QJsonValue::Null, imtassist::CMcpProtocol::EC_INVALID_REQUEST, QStringLiteral("The user may not use this endpoint"))), request);
	}

	const QByteArray userId = gqlContextPtr->GetUserId();
	if (!IsWithinRate(userId)){
		return CreateResponse(imtrest::IProtocolEngine::SC_TOO_MANY_REQUESTS, ToJson(imtassist::CMcpProtocol::CreateError(QJsonValue::Null, imtassist::CMcpProtocol::EC_INVALID_REQUEST, QStringLiteral("Too many requests"))), request);
	}

	QJsonParseError parseError;
	const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);
	if (parseError.error != QJsonParseError::NoError){
		return CreateResponse(imtrest::IProtocolEngine::SC_BAD_REQUEST, ToJson(imtassist::CMcpProtocol::CreateError(QJsonValue::Null, imtassist::CMcpProtocol::EC_PARSE_ERROR, QStringLiteral("Parse error"))), request);
	}

	imtassist::CAssistantRequestContext context(userId, gqlContextPtr->GetTenantId());
	context.SetCorrelationId(QUuid::createUuid().toByteArray(QUuid::WithoutBraces));
	context.SetTransportContext(istd::IChangeableSharedPtr(std::move(gqlContextPtr)));

	imtassist::CMcpProtocol::ServerInfo serverInfo;
	serverInfo.instructions = *m_instructionsAttrPtr;
	if (m_applicationInfoCompPtr.IsValid()){
		serverInfo.name = m_applicationInfoCompPtr->GetApplicationAttribute(ibase::IApplicationInfo::AA_APPLICATION_ID);
		serverInfo.version = m_applicationInfoCompPtr->GetApplicationAttribute(ibase::IApplicationInfo::AA_MAIN_VERSION);
	}

	if (serverInfo.name.isEmpty()){
		serverInfo.name = QStringLiteral("ImtCore");
	}

	const QJsonValue message = document.isObject() ? QJsonValue(document.object()) : QJsonValue(document.array());

	QJsonObject reply;
	if (!imtassist::CMcpProtocol::HandleMessage(message, context, m_toolService, serverInfo, reply)){
		return CreateResponse(imtrest::IProtocolEngine::SC_ACCEPTED, QByteArray(), request);
	}

	return CreateResponse(imtrest::IProtocolEngine::SC_OK, ToJson(reply), request);
}


imtrest::ConstResponsePtr CMcpServletComp::OnGet(
			const QByteArray& commandId,
			const imtrest::IRequest::CommandParams& /*commandParams*/,
			const HeadersMap& /*headers*/,
			const imtrest::CHttpRequest& request) const
{
	// The metadata of the protected resource tells OAuth clients where to get a token
	if (IsOAuthDiscoveryEnabled()){
		QByteArray path = commandId;
		while (path.startsWith('/')){
			path.remove(0, 1);
		}

		while (path.endsWith('/')){
			path.chop(1);
		}

		if (path == imtassist::CMcpProtocol::GetResourceMetadataPath(GetResourceUrl())){
			const QStringList authorizationServers = GetAuthorizationServers();

			QString resourceName;
			if (m_applicationInfoCompPtr.IsValid()){
				resourceName = m_applicationInfoCompPtr->GetApplicationAttribute(ibase::IApplicationInfo::AA_APPLICATION_NAME);
			}

			return CreateResponse(imtrest::IProtocolEngine::SC_OK, ToJson(imtassist::CMcpProtocol::CreateResourceMetadata(GetResourceUrl(), authorizationServers, resourceName)), request);
		}
	}

	// No stream of messages of the server
	return CreateResponse(imtrest::IProtocolEngine::SC_METHOD_NOT_ALLOWED, QByteArray(), request);
}


imtrest::ConstResponsePtr CMcpServletComp::OnDelete(
			const QByteArray& /*commandId*/,
			const imtrest::IRequest::CommandParams& /*commandParams*/,
			const HeadersMap& /*headers*/,
			const imtrest::CHttpRequest& request) const
{
	// No sessions
	return CreateResponse(imtrest::IProtocolEngine::SC_METHOD_NOT_ALLOWED, QByteArray(), request);
}


// reimplemented (icomp::CComponentBase)

void CMcpServletComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	m_toolService.SetActionRegistry(m_actionRegistryCompPtr.GetPtr());
	m_toolService.SetAuditLog(m_auditLogCompPtr.GetPtr());
	m_toolService.GetPreviewStore().SetTimeToLive(*m_previewTimeToLiveAttrPtr);
}


// private methods

imtrest::ConstResponsePtr CMcpServletComp::CreateResponse(int statusCode, const QByteArray& body, const imtrest::IRequest& request) const
{
	return imtrest::ConstResponsePtr(request.GetProtocolEngine().CreateResponse(request, statusCode, body, s_jsonContentType).PopInterfacePtr());
}


imtrest::ConstResponsePtr CMcpServletComp::CreateUnauthorizedResponse(bool isTokenSent, const imtrest::IRequest& request) const
{
	imtrest::ConstResponsePtr responsePtr = CreateResponse(imtrest::IProtocolEngine::SC_UNAUTHORIZED, QByteArray(), request);
	if (!IsOAuthDiscoveryEnabled()){
		return responsePtr;
	}

	imtrest::CHttpResponse* httpResponsePtr = dynamic_cast<imtrest::CHttpResponse*>(const_cast<imtrest::IResponse*>(responsePtr.GetPtr()));
	if (httpResponsePtr != nullptr){
		imtrest::IResponse::Headers headers = httpResponsePtr->GetHeaders();
		headers.insert(QByteArrayLiteral("www-authenticate"), imtassist::CMcpProtocol::CreateAuthenticateHeader(GetResourceUrl(), isTokenSent ? QByteArrayLiteral("invalid_token") : QByteArray()));
		httpResponsePtr->SetHeaders(headers);
	}

	return responsePtr;
}


bool CMcpServletComp::IsOAuthDiscoveryEnabled() const
{
	const QString resourceUrl = GetResourceUrl();

	return !resourceUrl.isEmpty() && !GetAuthorizationServers().isEmpty() && !imtassist::CMcpProtocol::GetResourceMetadataPath(resourceUrl).isEmpty();
}


QString CMcpServletComp::GetResourceUrl() const
{
	if (!(*m_resourceUrlAttrPtr).trimmed().isEmpty()){
		return (*m_resourceUrlAttrPtr).trimmed();
	}

	QString publicUrl = m_publicUrlParamCompPtr.IsValid() ? m_publicUrlParamCompPtr->GetText().trimmed() : QString();
	while (publicUrl.endsWith(QLatin1Char('/'))){
		publicUrl.chop(1);
	}

	if (publicUrl.isEmpty() || !m_applicationInfoCompPtr.IsValid()){
		return QString();
	}

	return QStringLiteral("%1/%2/mcp").arg(publicUrl, m_applicationInfoCompPtr->GetApplicationAttribute(ibase::IApplicationInfo::AA_APPLICATION_ID));
}


QStringList CMcpServletComp::GetAuthorizationServers() const
{
	QStringList retVal;

	const QString configured = m_authorizationServerParamCompPtr.IsValid() ? m_authorizationServerParamCompPtr->GetText().trimmed() : QString();
	if (!configured.isEmpty()){
		retVal.append(configured);

		return retVal;
	}

	for (int index = 0; index < m_authorizationServersAttrPtr.GetCount(); ++index){
		if (!m_authorizationServersAttrPtr[index].trimmed().isEmpty()){
			retVal.append(m_authorizationServersAttrPtr[index].trimmed());
		}
	}

	// No other server named: this server issues the tokens itself
	if (retVal.isEmpty() && m_publicUrlParamCompPtr.IsValid()){
		QString publicUrl = m_publicUrlParamCompPtr->GetText().trimmed();
		while (publicUrl.endsWith(QLatin1Char('/'))){
			publicUrl.chop(1);
		}

		if (!publicUrl.isEmpty()){
			retVal.append(publicUrl);
		}
	}

	return retVal;
}


bool CMcpServletComp::IsOriginAllowed(const HeadersMap& headers) const
{
	if (!headers.contains(QByteArrayLiteral("origin"))){
		return true;
	}

	const QByteArray origin = headers.value(QByteArrayLiteral("origin")).trimmed();
	for (int i = 0; i < m_allowedOriginsAttrPtr.GetCount(); ++i){
		if (m_allowedOriginsAttrPtr[i] == origin){
			return true;
		}
	}

	return false;
}


bool CMcpServletComp::IsWithinRate(const QByteArray& userId) const
{
	const int limit = *m_requestsPerMinuteAttrPtr;
	if (limit <= 0){
		return true;
	}

	const QDateTime now = QDateTime::currentDateTimeUtc();

	QMutexLocker lock(&m_rateMutex);

	RateWindow& window = m_rateWindows[userId];
	if (!window.start.isValid() || (window.start.secsTo(now) >= 60)){
		window.start = now;
		window.count = 0;
	}

	if (window.count >= limit){
		return false;
	}

	++window.count;

	// Windows of users that stopped calling are dropped now and then
	if (m_rateWindows.size() > 10000){
		for (auto iter = m_rateWindows.begin(); iter != m_rateWindows.end();){
			if (iter.value().start.secsTo(now) >= 60){
				iter = m_rateWindows.erase(iter);
			}
			else{
				++iter;
			}
		}
	}

	return true;
}


bool CMcpServletComp::HoldsPermission(const imtgql::IGqlContext& gqlContext) const
{
	const imtauth::IUserInfo* userInfoPtr = gqlContext.GetUserInfo();
	if (userInfoPtr == nullptr){
		return false;
	}

	/*
		The superuser of the server holds every permission, here as in the handlers. A personal or OAuth token (PAT) never
		counts as superuser: the context creator restricts its user to the scopes of the token (RestrictUserPermissions),
		which makes it an ordinary principal, so a token needs the permission in its scopes like any other.
	*/
	if (userInfoPtr->IsAdmin()){
		return true;
	}

	const QByteArray permission = *m_permissionAttrPtr;
	const QByteArrayList heldPermissions = imtauth::CollectHeldPermissions(
				imtservergql::GetUserPermissions(gqlContext),
				gqlContext.GetOrganizationPermissions(),
				{permission});

	return imtauth::HasPermission(heldPermissions, permission);
}


} // namespace imtassistgql


