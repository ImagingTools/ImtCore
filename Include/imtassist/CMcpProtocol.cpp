// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtassist/CMcpProtocol.h>


// Qt includes
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QUrl>


namespace imtassist
{


// public static methods

QStringList CMcpProtocol::GetSupportedVersions()
{
	return {QStringLiteral("2025-11-25"), QStringLiteral("2025-06-18"), QStringLiteral("2025-03-26")};
}


bool CMcpProtocol::HandleMessage(
			const QJsonValue& message,
			const CAssistantRequestContext& context,
			CAssistantToolService& toolService,
			const ServerInfo& serverInfo,
			QJsonObject& reply)
{
	reply = QJsonObject();

	if (!message.isObject()){
		// A batch (an array) is not part of the protocol since 2025-06-18
		reply = CreateError(QJsonValue::Null, EC_INVALID_REQUEST, QStringLiteral("Invalid request"));

		return true;
	}

	const QJsonObject request = message.toObject();
	const QJsonValue id = request.value(QStringLiteral("id"));
	const QString method = request.value(QStringLiteral("method")).toString();
	const bool hasId = request.contains(QStringLiteral("id")) && (id.isString() || id.isDouble());

	if (request.value(QStringLiteral("jsonrpc")).toString() != QLatin1String("2.0")){
		reply = CreateError(hasId ? id : QJsonValue(QJsonValue::Null), EC_INVALID_REQUEST, QStringLiteral("Invalid request"));

		return true;
	}

	if (method.isEmpty()){
		if (request.contains(QStringLiteral("result")) || request.contains(QStringLiteral("error"))){
			// An answer of the client: the server sends no requests, nothing to do
			return false;
		}

		reply = CreateError(hasId ? id : QJsonValue(QJsonValue::Null), EC_INVALID_REQUEST, QStringLiteral("Invalid request"));

		return true;
	}

	if (!request.contains(QStringLiteral("id"))){
		// Notifications (initialized, cancelled, ...) need no answer
		return false;
	}

	if (!hasId){
		reply = CreateError(QJsonValue::Null, EC_INVALID_REQUEST, QStringLiteral("Invalid request"));

		return true;
	}

	const QJsonValue paramsValue = request.value(QStringLiteral("params"));
	if (!paramsValue.isUndefined() && !paramsValue.isObject()){
		reply = CreateError(id, EC_INVALID_PARAMS, QStringLiteral("Invalid params"));

		return true;
	}

	const QJsonObject params = paramsValue.toObject();

	if (method == QLatin1String("initialize")){
		reply = CreateResult(id, Initialize(params, serverInfo));
	}
	else if (method == QLatin1String("ping")){
		reply = CreateResult(id, QJsonObject());
	}
	else if (method == QLatin1String("tools/list")){
		reply = CreateResult(id, ListTools(toolService));
	}
	else if (method == QLatin1String("tools/call")){
		const QString name = params.value(QStringLiteral("name")).toString();
		const QJsonValue arguments = params.value(QStringLiteral("arguments"));
		if (name.isEmpty() || (!arguments.isUndefined() && !arguments.isObject())){
			reply = CreateError(id, EC_INVALID_PARAMS, QStringLiteral("Invalid params"));
		}
		else{
			const CAssistantToolService::CallResult callResult = toolService.CallTool(context, name, arguments.toObject());
			if (callResult.status == CAssistantToolService::CS_UNKNOWN_TOOL){
				reply = CreateError(id, EC_INVALID_PARAMS, QStringLiteral("Unknown tool: %1").arg(name.left(128)));
			}
			else{
				reply = CreateResult(id, CreateToolResult(callResult));
			}
		}
	}
	else{
		reply = CreateError(id, EC_METHOD_NOT_FOUND, QStringLiteral("Method not found"));
	}

	return true;
}


QJsonObject CMcpProtocol::CreateError(const QJsonValue& id, int code, const QString& message)
{
	QJsonObject error;
	error["code"] = code;
	error["message"] = message;

	QJsonObject retVal;
	retVal["jsonrpc"] = QStringLiteral("2.0");
	retVal["id"] = id;
	retVal["error"] = error;

	return retVal;
}


QByteArray CMcpProtocol::GetAccessToken(const QByteArray& tokenHeader, const QByteArray& authorizationHeader)
{
	const QByteArray token = tokenHeader.trimmed();
	if (!token.isEmpty()){
		return token;
	}

	const QByteArray authorization = authorizationHeader.trimmed();
	if ((authorization.size() > 7) && (authorization.left(7).toLower() == QByteArrayLiteral("bearer "))){
		return authorization.mid(7).trimmed();
	}

	return QByteArray();
}


QByteArray CMcpProtocol::GetResourceMetadataPath(const QString& resourceUrl)
{
	const QUrl url(resourceUrl, QUrl::StrictMode);
	if (!url.isValid() || url.isRelative() || url.host().isEmpty()){
		return QByteArray();
	}

	QByteArray path = url.path(QUrl::FullyEncoded).toUtf8();
	while (path.endsWith('/')){
		path.chop(1);
	}

	return QByteArrayLiteral(".well-known/oauth-protected-resource") + path;
}


QString CMcpProtocol::GetResourceMetadataUrl(const QString& resourceUrl)
{
	const QByteArray path = GetResourceMetadataPath(resourceUrl);
	if (path.isEmpty()){
		return QString();
	}

	QUrl url(resourceUrl, QUrl::StrictMode);
	url.setPath(QStringLiteral("/") + QString::fromUtf8(path));
	url.setQuery(QString());
	url.setFragment(QString());

	return url.toString(QUrl::FullyEncoded);
}


QJsonObject CMcpProtocol::CreateResourceMetadata(const QString& resourceUrl, const QStringList& authorizationServers, const QString& resourceName)
{
	QJsonObject retVal;
	retVal["resource"] = resourceUrl;
	retVal["authorization_servers"] = QJsonArray::fromStringList(authorizationServers);
	retVal["bearer_methods_supported"] = QJsonArray{QStringLiteral("header")};
	if (!resourceName.isEmpty()){
		retVal["resource_name"] = resourceName;
	}

	return retVal;
}


QByteArray CMcpProtocol::CreateAuthenticateHeader(const QString& resourceUrl, const QByteArray& error)
{
	QByteArray retVal = QByteArrayLiteral("Bearer");
	QByteArrayList parameters;
	if (!error.isEmpty()){
		parameters.append(QByteArrayLiteral("error=\"") + error + '"');
	}

	const QString metadataUrl = GetResourceMetadataUrl(resourceUrl);
	if (!metadataUrl.isEmpty()){
		parameters.append(QByteArrayLiteral("resource_metadata=\"") + metadataUrl.toUtf8() + '"');
	}

	if (!parameters.isEmpty()){
		retVal += ' ' + parameters.join(", ");
	}

	return retVal;
}


// private static methods

QJsonObject CMcpProtocol::CreateResult(const QJsonValue& id, const QJsonObject& result)
{
	QJsonObject retVal;
	retVal["jsonrpc"] = QStringLiteral("2.0");
	retVal["id"] = id;
	retVal["result"] = result;

	return retVal;
}


QJsonObject CMcpProtocol::Initialize(const QJsonObject& params, const ServerInfo& serverInfo)
{
	const QStringList versions = GetSupportedVersions();
	const QString requestedVersion = params.value(QStringLiteral("protocolVersion")).toString();

	QJsonObject tools;
	tools["listChanged"] = false;

	QJsonObject capabilities;
	capabilities["tools"] = tools;

	QJsonObject info;
	info["name"] = serverInfo.name;
	info["version"] = serverInfo.version;

	QJsonObject retVal;
	retVal["protocolVersion"] = versions.contains(requestedVersion) ? requestedVersion : versions.first();
	retVal["capabilities"] = capabilities;
	retVal["serverInfo"] = info;
	if (!serverInfo.instructions.isEmpty()){
		retVal["instructions"] = serverInfo.instructions;
	}

	return retVal;
}


QJsonObject CMcpProtocol::ListTools(const CAssistantToolService& toolService)
{
	QJsonArray tools;
	for (const CAssistantToolService::Tool& tool: toolService.GetTools()){
		QJsonObject annotations;
		annotations["readOnlyHint"] = !tool.isChanging;
		annotations["openWorldHint"] = false;
		if (tool.name == CAssistantToolService::s_discardToolName){
			annotations["readOnlyHint"] = false;
			annotations["destructiveHint"] = false;
		}

		QJsonObject toolObject;
		toolObject["name"] = tool.name;
		toolObject["description"] = tool.description;
		toolObject["inputSchema"] = tool.inputSchema;
		toolObject["annotations"] = annotations;
		tools.append(toolObject);
	}

	QJsonObject retVal;
	retVal["tools"] = tools;

	return retVal;
}


QJsonObject CMcpProtocol::CreateToolResult(const CAssistantToolService::CallResult& callResult)
{
	const bool isError = (callResult.status != CAssistantToolService::CS_OK) && (callResult.status != CAssistantToolService::CS_PREVIEW_ALREADY_APPLIED);

	// The data of the action keeps its own keys below "result"
	QJsonObject structured;
	structured["status"] = QString::fromUtf8(CAssistantToolService::GetStatusCode(callResult.status));
	if (!callResult.text.isEmpty()){
		structured["message"] = callResult.text;
	}

	if (!callResult.data.isEmpty()){
		structured["result"] = callResult.data;
	}

	QJsonObject content;
	content["type"] = QStringLiteral("text");
	content["text"] = QString::fromUtf8(QJsonDocument(structured).toJson(QJsonDocument::Compact));

	QJsonObject retVal;
	retVal["content"] = QJsonArray({content});
	retVal["structuredContent"] = structured;
	retVal["isError"] = isError;

	return retVal;
}


} // namespace imtassist


