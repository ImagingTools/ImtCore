// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtservergql/CHttpGraphQLServletComp.h>

// Qt includes
#include <QtCore/QScopeGuard>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonArray>
#include <QtCore/QScopedValueRollback>

// ACF includes
#include <iprm/TParamsPtr.h>
#include <iprm/ISelectionParam.h>
#include <iprm/IOptionsList.h>

// ImtCore includes
#include <imtbase/imtbase.h>
#include <imtgql/CGqlRequest.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequestContextManager.h>
#include <imthttp/IProtocolEngine.h>


namespace imtservergql
{


namespace
{

struct ActiveRequest
{
	const CHttpGraphQLServletComp* servletPtr = nullptr;
	const imtgql::CGqlRequest* requestPtr = nullptr;
};

thread_local ActiveRequest s_activeRequest;


QString MaskToken(const QByteArray& token)
{
	if (token.isEmpty()){
		return QStringLiteral("<empty>");
	}

	return QStringLiteral("***") + QString::fromUtf8(token.right(4));
}

} // namespace


// protected methods

// reimplemented (IRequestHandler)

bool CHttpGraphQLServletComp::IsCommandSupported(const QByteArray& commandId) const
{
	if (m_applicationInfoCompPtr.IsValid()){
		QString appId = m_applicationInfoCompPtr->GetApplicationAttribute(ibase::IApplicationInfo::AA_APPLICATION_ID);
		if (commandId == appId + QStringLiteral("/graphql")){
			return true;
		}
	}

	return BaseClass::IsCommandSupported(commandId);
}


// reimplemented (imthttp::IRequestServlet)

imthttp::ConstResponsePtr CHttpGraphQLServletComp::OnPost(
	const QByteArray& /*commandId*/,
	const imthttp::IRequest::CommandParams& /*commandParams*/,
	const HeadersMap& headers,
	const imthttp::CHttpRequest& request) const
{
	// Ensure Clear() is called on every return path
	auto cleanup = qScopeGuard([]() {
		imtgql::CGqlRequestContextManager::Clear();
	});

	imtgql::CGqlRequest gqlRequest;
	QScopedValueRollback<ActiveRequest> activeRequest(s_activeRequest, {this, &gqlRequest});

	qsizetype errorPosition = -1;
	const QByteArray requestBody = request.GetBody();
	if (!gqlRequest.ParseQuery(requestBody, errorPosition)){
		qCritical() << __FILE__ << __LINE__ << QStringLiteral("Error when parsing request; Error position: '%1'").arg(errorPosition);

		return GenerateError(StatusCode::SC_BAD_REQUEST, QStringLiteral("Request is incorrect"), request);
	}

	const QByteArray gqlCommand = gqlRequest.GetCommandId();
	const QByteArray token = headers.value(imtbase::s_authenticationTokenHeaderId);

	// Set protocol version - RFC 2616: 4.2 case-insensitive header comparison
	for (HeadersMap::const_iterator headerIter = headers.cbegin(); headerIter != headers.cend(); ++headerIter) {
		// find header. compare with lowercase. RFC 2616: 4.2
		if (headerIter.key().toLower() == imtbase::s_protocolVersionHeaderId.toLower()) {
			const QByteArray& protocolVersion = *headerIter;
			gqlRequest.SetProtocolVersion(protocolVersion);

			break;
		}
	}

	if (m_gqlContextCreatorCompPtr.IsValid()){
		imtgql::IGqlContextCreator::ContextCreationError contextError;
		imtgql::IGqlContextUniquePtr gqlContextPtr = m_gqlContextCreatorCompPtr->CreateGqlContext(headers, contextError);
		if (!gqlContextPtr.IsValid()){
			const QString maskedToken = MaskToken(token);
			if (contextError.status == imtgql::IGqlContextCreator::CCS_UNAUTHORIZED){
				// Client should refresh the access token; log detail for diagnostics.
				SendWarningMessage(
							0,
							QStringLiteral("HTTP GraphQL auth rejected (401 Unauthorized) for Command-ID '%1', token %2: %3")
									.arg(gqlCommand, maskedToken, contextError.message),
							QStringLiteral("GraphQL - servlet"));
				return CreateResponse(StatusCode::SC_UNAUTHORIZED, QByteArray(), request);
			}
			if (contextError.status == imtgql::IGqlContextCreator::CCS_FORBIDDEN){
				SendWarningMessage(
							0,
							QStringLiteral("HTTP GraphQL auth rejected (403 Forbidden) for Command-ID '%1', token %2: %3")
									.arg(gqlCommand, maskedToken, contextError.message),
							QStringLiteral("GraphQL - servlet"));
				return CreateResponse(StatusCode::SC_FORBIDDEN, BuildGqlErrorJson(gqlCommand, contextError.message, QStringLiteral("Forbidden")), request, QByteArrayLiteral("application/json; charset=utf-8"));
			}

			SendCriticalMessage(
						0,
						QStringLiteral("Unable to create a GraphQL context for the access token '%1' for Command-ID: '%2'. Error: '%3'")
											.arg(maskedToken, QString(gqlCommand), contextError.message),
						QStringLiteral("GraphQL - servlet"));
			return GenerateError(StatusCode::SC_INTERNAL_SERVER_ERROR, QStringLiteral("Request context is invalid"), request);
		}

		gqlRequest.SetGqlContext(std::move(gqlContextPtr));
	}
	else{
		// No GqlContextCreator wired for this servlet's assembly: every request is
		// processed with no context attached, so any downstream permission check
		// sees an anonymous caller regardless of the token supplied. This is a
		// static misconfiguration (a missing "AuthenticationManager"-style
		// attribute wire-up somewhere in the .acc chain), not a per-request
		// condition, so log it loudly instead of silently degrading to anonymous
		// access - see Docs/GQL_CONTEXT_THREAD_PROPAGATION_BUG.md.
		SendCriticalMessage(
					0,
					QStringLiteral("GqlContextCreator is not configured for this servlet - Command-ID: '%1' will be processed with no request context (caller will appear anonymous to every permission check).")
										.arg(gqlCommand),
					QStringLiteral("GraphQL - servlet"));
	}

	if (*m_isAnonymousDeniedAttrPtr){
		const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
		const bool isLoggedIn = (contextPtr != nullptr) && (contextPtr->GetUserInfo() != nullptr);
		if (!isLoggedIn && !IsAnonymousCommand(gqlCommand, request)){
			SendWarningMessage(
						0,
						QStringLiteral("HTTP GraphQL request without login refused (401 Unauthorized) for Command-ID '%1' from '%2'")
								.arg(QString::fromUtf8(gqlCommand), request.GetRemoteAddress().toString()),
						QStringLiteral("GraphQL - servlet"));

			return CreateResponse(StatusCode::SC_UNAUTHORIZED, QByteArray(), request);
		}
	}

	QByteArray responseData;
	bool isSuccessful = false;

	int dataControllersCount = m_gqlRequestHandlerCompPtr.GetCount();
	for (int index = 0; index < dataControllersCount; index++){
		const imtgql::IGqlRequestHandler* requestHandlerPtr = m_gqlRequestHandlerCompPtr[index];
		if (requestHandlerPtr == nullptr){
			continue;
		}

		if (!requestHandlerPtr->IsRequestSupported(gqlRequest)) {
			// unsupported request
			continue;
		}

		QString errorMessage;
		QString errorType = QStringLiteral("Warning");
		imtgql::CGqlRequestContextManager::ForwardedErrorScope forwardedError(token, errorMessage);
		QJsonObject sourceItemObj = requestHandlerPtr->CreateResponse(gqlRequest, errorMessage);

		bool isError = sourceItemObj.isEmpty();

		// Detect if result model itself contains an "errors" child
		if (!isError) {
			if (sourceItemObj.contains(QStringLiteral("errors"))) {
				isError = true;
				QJsonObject errorsObj = sourceItemObj.value(QStringLiteral("errors")).toObject();
				if (errorsObj.contains(QStringLiteral("message"))) {
					errorMessage = errorsObj.value(QStringLiteral("message")).toString();
				}

				if (errorsObj.contains(QStringLiteral("type"))) {
					errorType = errorsObj.value(QStringLiteral("type")).toString();
				}
			}
		}

		if (isError) {
			if (forwardedError.IsUnauthorized()){
				if (m_gqlContextCreatorCompPtr.IsValid()){
					m_gqlContextCreatorCompPtr->InvalidateTokenCache(token);
				}
				errorType = QStringLiteral("Unauthorized");
			}

			// The access cached here may be older than the refusal of the upstream, for example when the organization of the
			// session was closed meanwhile. It is read again: only a session refused here too is answered as forbidden.
			if (forwardedError.IsForbidden() && m_gqlContextCreatorCompPtr.IsValid()){
				m_gqlContextCreatorCompPtr->InvalidateTokenCache(token);
				imtgql::IGqlContextCreator::ContextCreationError contextError;
				const imtgql::IGqlContextUniquePtr currentContextPtr = m_gqlContextCreatorCompPtr->CreateGqlContext(headers, contextError);
				if (!currentContextPtr.IsValid() && contextError.status == imtgql::IGqlContextCreator::CCS_FORBIDDEN){
					SendWarningMessage(
								0,
								QStringLiteral("HTTP GraphQL auth rejected (403 Forbidden) by the upstream for Command-ID '%1', token %2: %3")
										.arg(gqlCommand, MaskToken(token), contextError.message),
								QStringLiteral("GraphQL - servlet"));
					return CreateResponse(StatusCode::SC_FORBIDDEN, BuildGqlErrorJson(gqlCommand, contextError.message, QStringLiteral("Forbidden")), request, QByteArrayLiteral("application/json; charset=utf-8"));
				}
			}

			// Permission handler reports unauthenticated callers as type Unauthorized.
			// Map to HTTP 401 so clients run the same reactive refresh path as expired JWT.
			if (errorType.compare(QStringLiteral("Unauthorized"), Qt::CaseInsensitive) == 0){
				SendWarningMessage(
							0,
							QStringLiteral("HTTP GraphQL auth rejected (401 Unauthorized) for Command-ID '%1': %2")
									.arg(gqlCommand, errorMessage),
							QStringLiteral("GraphQL - servlet"));
				return CreateResponse(StatusCode::SC_UNAUTHORIZED, QByteArray(), request);
			}

			responseData = BuildGqlErrorJson(gqlCommand, errorMessage, errorType);
			isSuccessful = !responseData.isEmpty();
		}
		else {
			// Success path: wrap source data under "data" → commandId
			QJsonObject rootObj;
			QJsonObject dataWrapperObj;
			QJsonValue sourceData = sourceItemObj.contains(QStringLiteral("data"))
				? sourceItemObj.value(QStringLiteral("data"))
				: QJsonValue(sourceItemObj);

			dataWrapperObj.insert(QString::fromUtf8(gqlCommand), sourceData);
			rootObj.insert(QStringLiteral("data"), dataWrapperObj);

			QJsonDocument doc(rootObj);
			responseData = doc.toJson(QJsonDocument::Compact);
			isSuccessful = true;
		}

		break;
	}

	// If we have a GraphQL JSON response (Success OR Warning/Execution Error)
	// We return 200 OK so the client can read the { data: null, errors: [...] } structure.
	if (!responseData.isEmpty()){
		return CreateResponse(
					StatusCode::SC_OK,
					responseData,
					request,
					QByteArrayLiteral("application/json; charset=utf-8"));;
	}

	// If no handler supported the request (isSuccessful is still false)
	// or if the loop never ran/serialization failed.
	if (!isSuccessful){
		QString invalidCommandMessage;
		if (gqlCommand.isEmpty()){
			invalidCommandMessage = QStringLiteral("Invalid GraphQL command");
		}
		else{
			invalidCommandMessage = QStringLiteral("Invalid command request: '%1'").arg(gqlCommand);
		}

		SendErrorMessage(0, invalidCommandMessage, QStringLiteral("GraphQL - servlet"));

		// Return 400 because this is a transport/routing failure, not a business logic error.
		QByteArray errorJson = BuildGqlErrorJson(gqlCommand, invalidCommandMessage, QStringLiteral("Error"));
		return CreateResponse(
					StatusCode::SC_BAD_REQUEST,
					errorJson,
					request,
					QByteArrayLiteral("application/json; charset=utf-8"));
	}

	// Fallback for unexpected internal state
	SendErrorMessage(0, QStringLiteral("Internal server error for command '%1'").arg(gqlCommand), QStringLiteral("GraphQL - servlet"));
	return GenerateError(StatusCode::SC_INTERNAL_SERVER_ERROR, QStringLiteral("Request is incorrect"), request);
}


// reimplemented (imtgql::IGqlRequestProvider)

const imtgql::IGqlRequest* CHttpGraphQLServletComp::GetGqlRequest() const
{
	return s_activeRequest.servletPtr == this ? s_activeRequest.requestPtr : nullptr;
}


// private methods

imthttp::ConstResponsePtr CHttpGraphQLServletComp::CreateResponse(
	const StatusCode& statusCode,
	const QByteArray& payload,
	const imthttp::IRequest& request,
	const QByteArray& contentTypeId) const
{
	return imthttp::ConstResponsePtr(request.GetProtocolEngine().CreateResponse(request, statusCode, payload, contentTypeId).PopInterfacePtr());
}


imthttp::ConstResponsePtr CHttpGraphQLServletComp::GenerateError(
	const StatusCode& errorCode,
	const QString& errorString,
	const imthttp::CHttpRequest& request) const
{
	// Default type to "Error" for 400/500 codes.
	QByteArray responseJson = BuildGqlErrorJson(QByteArray(), errorString, QStringLiteral("Error"));

	return imthttp::ConstResponsePtr(
		request.GetProtocolEngine().CreateResponse(
									   request,
									   errorCode,
									   responseJson,
									   QByteArrayLiteral("application/json;charset=utf-8")).PopInterfacePtr());
}


QByteArray CHttpGraphQLServletComp::BuildGqlErrorJson(
	const QByteArray& gqlCommand,
	const QString& message,
	const QString& type) const
{
	QJsonObject rootObj;

	QJsonArray errorsArr;
	QJsonObject errorObj;
	errorObj.insert(QStringLiteral("message"), message);

	// path: [ "CommandName" ]
	if (!gqlCommand.isEmpty()) {
		QJsonArray pathArr;
		pathArr.append(QString::fromUtf8(gqlCommand));
		errorObj.insert(QStringLiteral("path"), pathArr);
	}

	// extensions: { "type": "Warning/Error" }
	QJsonObject extObj;
	extObj.insert(QStringLiteral("type"), type);
	errorObj.insert(QStringLiteral("extensions"), extObj);

	errorsArr.append(errorObj);
	rootObj.insert(QStringLiteral("errors"), errorsArr);

	QJsonDocument doc(rootObj);
	return doc.toJson(QJsonDocument::Compact);
}


bool CHttpGraphQLServletComp::IsAnonymousCommand(const QByteArray& gqlCommand, const imthttp::CHttpRequest& request) const
{
	for (int index = 0; index < m_anonymousCommandIdsAttrPtr.GetCount(); ++index){
		if (m_anonymousCommandIdsAttrPtr[index] == gqlCommand){
			return true;
		}
	}

	for (int index = 0; index < m_localAnonymousCommandIdsAttrPtr.GetCount(); ++index){
		if (m_localAnonymousCommandIdsAttrPtr[index] == gqlCommand){
			// Requests from the connection to an upstream server carry no address: they are not local
			return request.GetRemoteAddress().isLoopback();
		}
	}

	return false;
}


} // namespace imtservergql
