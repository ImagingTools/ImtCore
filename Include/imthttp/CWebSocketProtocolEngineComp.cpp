// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imthttp/CWebSocketProtocolEngineComp.h>


// ACF includes
#include <imod/TModelWrap.h>

// ImtCore includes
#include <imthttp/CWebSocketRequest.h>
#include <imthttp/CWebSocketResponse.h>
#include <imthttp/ProtocolTypeIds.h>


namespace imthttp
{


// public methods

// reimplemented (IProtocolEngine)

QByteArray CWebSocketProtocolEngineComp::GetProtocolTypeId() const
{
	return ProtocolTypeIds::s_webSocket;
}


IProtocolEngine::ProtocolPattern CWebSocketProtocolEngineComp::GetProtocolPattern() const
{
	return PP_STREAMING;
}


const iser::IVersionInfo* CWebSocketProtocolEngineComp::GetProtocolVersion() const
{
	return nullptr;
}


bool CWebSocketProtocolEngineComp::GetProtocolStatusCode(int /*statusCode*/, int& protocolStatusCode, QByteArray& statusCodeLiteral) const
{
	protocolStatusCode = 200;
	statusCodeLiteral = "OK";
	return true;
}


imthttp::IRequestUniquePtr CWebSocketProtocolEngineComp::CreateRequest(const IRequestServlet& requestHandler) const
{
	CWebSocketRequest* webSocketRequest = new CWebSocketRequest(requestHandler, *this);

	return webSocketRequest;
}


imthttp::IRequestUniquePtr CWebSocketProtocolEngineComp::CreateRequestForSend(
		const IRequestServlet& requestHandler,
		int /*statusCode*/,
		const QByteArray& data,
		const QByteArray& /*dataTypeId*/) const
{
	CWebSocketRequest* webSocketRequest = new CWebSocketRequest(requestHandler, *this);
	webSocketRequest->SetBody(data);

	return webSocketRequest;
}


imthttp::IResponseUniquePtr CWebSocketProtocolEngineComp::CreateResponse(
			const IRequest& /*request*/,
			int statusCode,
			const QByteArray& data,
			const QByteArray& dataTypeId) const
{
	return new CWebSocketResponse(statusCode, data, dataTypeId, *this);
}


// protected methods

// reimplemented (icomp::CComponentBase)

void CWebSocketProtocolEngineComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();
}


} // namespace imthttp


