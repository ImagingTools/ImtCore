// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imthttp/IProtocolEngine.h>
#include <imtrest/CHttpServletCompBase.h>
#include <imtgql/IGqlRequestHandler.h>
#include <imtgql/IGqlContextCreator.h>
#include <imtgql/IGqlRequestProvider.h>
#include <imtbase/IObjectCollection.h>


namespace imtservergql
{


/**
	HTTP servlet of the GraphQL requests.

	A request without credentials gets an anonymous context, and the handlers decide on it
	(for example with their command permissions). With DenyAnonymousRequests the servlet refuses
	such a request itself (HTTP 401), except the commands that must work before the login
	(AnonymousCommandIds) and those served without login only to this computer
	(LocalAnonymousCommandIds, the remote address is a loopback one), for example the creation of
	the first superuser. A caller is logged in when its context has a user.
*/
class CHttpGraphQLServletComp: public imtrest::CHttpServletCompBase, virtual public imtgql::IGqlRequestProvider
{
public:
	using BaseClass = imtrest::CHttpServletCompBase;
	using StatusCode = imthttp::IProtocolEngine::StatusCode;

	I_BEGIN_COMPONENT(CHttpGraphQLServletComp);
		I_REGISTER_INTERFACE(imtgql::IGqlRequestProvider);
		I_ASSIGN_MULTI_0(m_gqlRequestHandlerCompPtr, "GqlRequestHandler", "Handler for GraphQL-request", true);
		I_ASSIGN(m_gqlContextCreatorCompPtr, "GqlContextCreator", "GraphQL-related context creator", false, "AuthenticationManager");
		I_ASSIGN(m_isAnonymousDeniedAttrPtr, "DenyAnonymousRequests", "Refuse the requests of callers who have not logged in (HTTP 401), except the commands of AnonymousCommandIds and LocalAnonymousCommandIds", true, false);
		I_ASSIGN_MULTI_0(m_anonymousCommandIdsAttrPtr, "AnonymousCommandIds", "With DenyAnonymousRequests: commands served without login, such as the login itself", false);
		I_ASSIGN_MULTI_0(m_localAnonymousCommandIdsAttrPtr, "LocalAnonymousCommandIds", "With DenyAnonymousRequests: commands served without login only to this computer (loopback address), such as the creation of the first superuser", false);
	I_END_COMPONENT;

protected:
	// reimplemented (IRequestHandler)
	virtual bool IsCommandSupported(const QByteArray& commandId) const override;

	// reimplemented (imtrest::CHttpServletCompBase)
	virtual imthttp::ConstResponsePtr OnPost(const QByteArray& commandId, const imthttp::IRequest::CommandParams& commandParams, const HeadersMap& headers, const imthttp::CHttpRequest& request) const override;

	// reimplemented (imtgql::IGqlRequestProvider)
	virtual const imtgql::IGqlRequest* GetGqlRequest() const override;

private:
	imthttp::ConstResponsePtr CreateResponse(
				const StatusCode& statusCode,
				const QByteArray& payload,
				const imthttp::IRequest& request,
				const QByteArray& contentTypeId = "text/plain; charset=utf-8") const;
	imthttp::ConstResponsePtr GenerateError(
				const StatusCode& errorCode,
				const QString& errorString,
				const imthttp::CHttpRequest& request) const;
	QByteArray BuildGqlErrorJson(
				const QByteArray& gqlCommand,
				const QString& message,
				const QString& type) const;
	/**
		Tells if a caller who has not logged in may send the command (DenyAnonymousRequests).
	*/
	bool IsAnonymousCommand(const QByteArray& gqlCommand, const imthttp::CHttpRequest& request) const;

private:
	I_MULTIREF(imtgql::IGqlRequestHandler, m_gqlRequestHandlerCompPtr);
	I_REF(imtgql::IGqlContextCreator, m_gqlContextCreatorCompPtr);
	I_ATTR(bool, m_isAnonymousDeniedAttrPtr);
	I_MULTIATTR(QByteArray, m_anonymousCommandIdsAttrPtr);
	I_MULTIATTR(QByteArray, m_localAnonymousCommandIdsAttrPtr);
};


} // namespace imtservergql

