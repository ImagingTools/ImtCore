// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QJsonObject>
#include <QtCore/QJsonValue>
#include <QtCore/QStringList>

// ImtCore includes
#include <imtassist/CAssistantToolService.h>


namespace imtassist
{


/**
	The messages of the Model Context Protocol (MCP) that the server answers: JSON-RPC 2.0 with the methods
	\c initialize, \c ping, \c tools/list and \c tools/call; notifications are accepted without an answer.
	The transport (HTTP) and the authentication of the user are the business of the caller.

	A tool that fails answers a result with \c isError, so the agent can read why; an unknown tool or a request that
	is not JSON-RPC answers an error of the protocol.

	\ingroup imtassist
*/
class CMcpProtocol
{
public:
	enum ErrorCode
	{
		EC_PARSE_ERROR = -32700,
		EC_INVALID_REQUEST = -32600,
		EC_METHOD_NOT_FOUND = -32601,
		EC_INVALID_PARAMS = -32602,
		EC_INTERNAL_ERROR = -32603
	};

	struct ServerInfo
	{
		QString name;
		QString version;
		/**
			How to use the server, for the model of the agent.
		*/
		QString instructions;
	};

	/**
		Versions of the protocol the server speaks, the newest first.
	*/
	static QStringList GetSupportedVersions();

	/**
		Answer a message.
		\param reply	Receives the answer.
		\return False if the message needs no answer (a notification or an answer of the client).
	*/
	static bool HandleMessage(
				const QJsonValue& message,
				const CAssistantRequestContext& context,
				CAssistantToolService& toolService,
				const ServerInfo& serverInfo,
				QJsonObject& reply);

	static QJsonObject CreateError(const QJsonValue& id, int code, const QString& message);

	/**
		Access token of an HTTP request: the value of \c x-authentication-token, else the bearer token of \c Authorization.
	*/
	static QByteArray GetAccessToken(const QByteArray& tokenHeader, const QByteArray& authorizationHeader);

	/**
		Path of the metadata of a protected resource (RFC 9728, section 3.1), without a leading slash:
		https://host/ProLife/mcp gives .well-known/oauth-protected-resource/ProLife/mcp. Empty for an invalid URL.
	*/
	static QByteArray GetResourceMetadataPath(const QString& resourceUrl);

	/**
		URL of the metadata of a protected resource.
	*/
	static QString GetResourceMetadataUrl(const QString& resourceUrl);

	/**
		Metadata of a protected resource (RFC 9728): the resource, its authorization servers and how tokens are sent.
	*/
	static QJsonObject CreateResourceMetadata(const QString& resourceUrl, const QStringList& authorizationServers, const QString& resourceName);

	/**
		Value of the header WWW-Authenticate of an answer 401, pointing the client to the metadata of the resource.
		\param error	"invalid_token" when a token was sent but not accepted, empty when none was sent.
	*/
	static QByteArray CreateAuthenticateHeader(const QString& resourceUrl, const QByteArray& error);

private:
	static QJsonObject CreateResult(const QJsonValue& id, const QJsonObject& result);
	static QJsonObject Initialize(const QJsonObject& params, const ServerInfo& serverInfo);
	static QJsonObject ListTools(const CAssistantToolService& toolService);
	static QJsonObject CreateToolResult(const CAssistantToolService::CallResult& callResult);
};


} // namespace imtassist


