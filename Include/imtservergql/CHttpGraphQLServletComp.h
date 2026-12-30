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


class CHttpGraphQLServletComp: public imtrest::CHttpServletCompBase, virtual public imtgql::IGqlRequestProvider
{
public:
	using BaseClass = imtrest::CHttpServletCompBase;
	using StatusCode = imthttp::IProtocolEngine::StatusCode;

	I_BEGIN_COMPONENT(CHttpGraphQLServletComp);
		I_REGISTER_INTERFACE(imtgql::IGqlRequestProvider);
		I_ASSIGN_MULTI_0(m_gqlRequestHandlerCompPtr, "GqlRequestHandler", "Handler for GraphQL-request", true);
		I_ASSIGN(m_gqlContextCreatorCompPtr, "GqlContextCreator", "GraphQL-related context creator", false, "AuthenticationManager");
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

private:
	I_MULTIREF(imtgql::IGqlRequestHandler, m_gqlRequestHandlerCompPtr);
	I_REF(imtgql::IGqlContextCreator, m_gqlContextCreatorCompPtr);
};


} // namespace imtservergql

