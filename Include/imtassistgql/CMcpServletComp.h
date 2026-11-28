// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QMap>
#include <QtCore/QMutex>

// ACF includes
#include <iprm/ITextParam.h>

// ImtCore includes
#include <imtrest/CHttpServletCompBase.h>
#include <imtgql/IGqlContextCreator.h>
#include <imtassist/CAssistantToolService.h>
#include <imtassist/IAssistantActionRegistry.h>
#include <imtassist/IAssistantAuditLog.h>


namespace imtassistgql
{


/**
	MCP endpoint of a server (Model Context Protocol, Streamable HTTP): an AI agent of the customer, e.g. Claude,
	uses the actions of the assistant as tools with the rights of the user.

	- Path: \c <application ID>/mcp (attribute \c CommandId for another one); \c POST with one JSON-RPC message, the
	  answer is \c application/json. No session and no event stream: \c GET and \c DELETE answer 405.
	- Authentication: the personal access token of the user in \c Authorization: Bearer or \c x-authentication-token;
	  the context creator of the server checks it like for GraphQL. The calls act in the organization of the token.
	- The user must hold \c McpPermission (default \c /Administration/Assistant/UseMcp). It is not in the default scope
	  of the organizations, so an organization uses MCP only after its scope and a role allow it.
	- A request with an \c Origin header is refused unless the origin is allowed (\c AllowedOrigins), against websites
	  that send requests from the browser of the user.
	- Limits: \c MaxRequestSize, \c RequestsPerMinute per user.
	- Changes are prepared and applied in two calls (CAssistantToolService). Parameter values and results are not logged.

	\ingroup imtassistgql
*/
class CMcpServletComp: public imtrest::CHttpServletCompBase
{
public:
	typedef imtrest::CHttpServletCompBase BaseClass;

	I_BEGIN_COMPONENT(CMcpServletComp);
		I_ASSIGN(m_gqlContextCreatorCompPtr, "GqlContextCreator", "Creates the context of the user from the access token", true, "AuthenticationManager");
		I_ASSIGN(m_actionRegistryCompPtr, "ActionRegistry", "Actions published as tools", true, "ActionRegistry");
		I_ASSIGN(m_auditLogCompPtr, "AuditLog", "Audit log of the calls, without values", false, "AuditLog");
		I_ASSIGN(m_permissionAttrPtr, "McpPermission", "Permission the user needs to use the endpoint", true, "/Administration/Assistant/UseMcp");
		I_ASSIGN(m_instructionsAttrPtr, "Instructions", "How the agent should use the server", true, "Tools of the server, with the rights of the user. Learn the product with knowledge_search and knowledge_read and the API with api_listCommands and api_describeCommand before you read or change data. Changing tools only prepare a change: show the preview to the user and call assistant_applyChange only after the user confirmed it. Never invent IDs: find them first.");
		I_ASSIGN_MULTI_0(m_allowedOriginsAttrPtr, "AllowedOrigins", "Origins of browser requests that are allowed; requests with another Origin header are refused", false);
		I_ASSIGN(m_maxRequestSizeAttrPtr, "MaxRequestSize", "Largest accepted request body in bytes", true, 2 * 1024 * 1024);
		I_ASSIGN(m_requestsPerMinuteAttrPtr, "RequestsPerMinute", "Requests per user and minute; 0 for no limit", true, 120);
		I_ASSIGN(m_previewTimeToLiveAttrPtr, "PreviewTimeToLive", "Seconds a prepared change can be applied", true, 600);
		I_ASSIGN(m_publicUrlParamCompPtr, "PublicUrlParam", "Public URL of this server from the settings, e.g. https://host; gives the resource URL <PublicUrl>/<application>/mcp", false, "PublicUrlParam");
		I_ASSIGN(m_resourceUrlAttrPtr, "ResourceUrl", "Public URL of this endpoint, used instead of the one from PublicUrlParam when not empty", true, "");
		I_ASSIGN(m_authorizationServerParamCompPtr, "AuthorizationServerParam", "Issuer of the OAuth tokens from the settings, e.g. https://puma.example.com", false, "AuthorizationServerParam");
		I_ASSIGN_MULTI_0(m_authorizationServersAttrPtr, "AuthorizationServers", "Issuers of the OAuth tokens accepted here when AuthorizationServerParam is empty; none: this server itself (PublicUrlParam)", false);
	I_END_COMPONENT;

	CMcpServletComp();

	// reimplemented (imtrest::IRequestServlet)
	virtual bool IsCommandSupported(const QByteArray& commandId) const override;

protected:
	// reimplemented (imtrest::CHttpServletCompBase)
	virtual imtrest::ConstResponsePtr OnPost(
				const QByteArray& commandId,
				const imtrest::IRequest::CommandParams& commandParams,
				const HeadersMap& headers,
				const imtrest::CHttpRequest& request) const override;
	virtual imtrest::ConstResponsePtr OnGet(
				const QByteArray& commandId,
				const imtrest::IRequest::CommandParams& commandParams,
				const HeadersMap& headers,
				const imtrest::CHttpRequest& request) const override;
	virtual imtrest::ConstResponsePtr OnDelete(
				const QByteArray& commandId,
				const imtrest::IRequest::CommandParams& commandParams,
				const HeadersMap& headers,
				const imtrest::CHttpRequest& request) const override;

	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;

private:
	imtrest::ConstResponsePtr CreateResponse(int statusCode, const QByteArray& body, const imtrest::IRequest& request) const;
	bool IsOriginAllowed(const HeadersMap& headers) const;
	bool IsWithinRate(const QByteArray& userId) const;
	bool HoldsPermission(const imtgql::IGqlContext& gqlContext) const;

	/**
		Answer 401 that tells an OAuth client where to get a token (RFC 9728, section 5.1).
	*/
	imtrest::ConstResponsePtr CreateUnauthorizedResponse(bool isTokenSent, const imtrest::IRequest& request) const;
	bool IsOAuthDiscoveryEnabled() const;
	QString GetResourceUrl() const;
	QStringList GetAuthorizationServers() const;

private:
	I_REF(imtgql::IGqlContextCreator, m_gqlContextCreatorCompPtr);
	I_REF(imtassist::IAssistantActionRegistry, m_actionRegistryCompPtr);
	I_REF(imtassist::IAssistantAuditLog, m_auditLogCompPtr);
	I_ATTR(QByteArray, m_permissionAttrPtr);
	I_TEXTATTR(m_instructionsAttrPtr);
	I_MULTIATTR(QByteArray, m_allowedOriginsAttrPtr);
	I_ATTR(int, m_maxRequestSizeAttrPtr);
	I_ATTR(int, m_requestsPerMinuteAttrPtr);
	I_ATTR(int, m_previewTimeToLiveAttrPtr);
	I_REF(iprm::ITextParam, m_publicUrlParamCompPtr);
	I_TEXTATTR(m_resourceUrlAttrPtr);
	I_REF(iprm::ITextParam, m_authorizationServerParamCompPtr);
	I_MULTITEXTATTR(m_authorizationServersAttrPtr);

	mutable imtassist::CAssistantToolService m_toolService;

	struct RateWindow
	{
		QDateTime start;
		int count = 0;
	};

	mutable QMutex m_rateMutex;
	mutable QMap<QByteArray, RateWindow> m_rateWindows;
};


} // namespace imtassistgql


