// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtservergql/CAuthenticationGuardServletComp.h>


// ImtCore includes
#include <imthttp/CHttpRequest.h>
#include <imthttp/IProtocolEngine.h>


namespace imtservergql
{


// reimplemented (imthttp::IRequestServlet)

bool CAuthenticationGuardServletComp::IsCommandSupported(const QByteArray& commandId) const
{
	return m_servletCompPtr.IsValid() && m_servletCompPtr->IsCommandSupported(commandId);
}


imthttp::ConstResponsePtr CAuthenticationGuardServletComp::ProcessRequest(const imthttp::IRequest& request, const QByteArray& subCommandId) const
{
	if (!m_servletCompPtr.IsValid()){
		SendErrorMessage(0, QStringLiteral("No servlet to pass the request on to"));

		return imthttp::ConstResponsePtr();
	}

	if (*m_isAnonymousDeniedAttrPtr && !IsLoggedIn(request)){
		const imthttp::CHttpRequest* httpRequestPtr = dynamic_cast<const imthttp::CHttpRequest*>(&request);
		SendWarningMessage(
					0,
					QStringLiteral("Request without login refused (401 Unauthorized) for '%1' from '%2'")
							.arg(
								QString::fromUtf8(request.GetCommandId()),
								(httpRequestPtr != nullptr) ? httpRequestPtr->GetRemoteAddress().toString() : QString()),
					QStringLiteral("Authentication guard"));

		return imthttp::ConstResponsePtr(
					request.GetProtocolEngine().CreateResponse(
								request,
								imthttp::IProtocolEngine::SC_UNAUTHORIZED,
								QByteArray(),
								QByteArrayLiteral("text/plain; charset=utf-8")).PopInterfacePtr());
	}

	return m_servletCompPtr->ProcessRequest(request, subCommandId);
}


// private methods

bool CAuthenticationGuardServletComp::IsLoggedIn(const imthttp::IRequest& request) const
{
	const imthttp::CHttpRequest* httpRequestPtr = dynamic_cast<const imthttp::CHttpRequest*>(&request);
	if (httpRequestPtr == nullptr || !m_gqlContextCreatorCompPtr.IsValid()){
		return false;
	}

	QByteArray commandId;
	imthttp::IRequest::CommandParams commandParams;
	HeadersMap headers;
	ExtractRequestInfo(*httpRequestPtr, commandId, commandParams, headers);

	imtgql::IGqlContextCreator::ContextCreationError error;
	const imtgql::IGqlContextUniquePtr contextPtr = m_gqlContextCreatorCompPtr->CreateGqlContext(headers, error);

	return contextPtr.IsValid() && (contextPtr->GetUserInfo() != nullptr);
}


} // namespace imtservergql


