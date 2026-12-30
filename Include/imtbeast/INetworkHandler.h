// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imthttp/IRequest.h>
#include <imtbeast/imtbeast.h>
#include <imtbeast/IWebSocketSession.h>
#include <imtbeast/WebSocketHandshake.h>


namespace imtbeast
{


/**
	User of the network.
*/
class INetworkHandler
{
public:
	virtual ~INetworkHandler() = default;

	/**
		A WebSocket connection is opened. It is called by a thread of the network and must not wait.
	*/
	virtual WebSocketSessionPtr OpenWebSocket(ConnectionId connectionId, const WebSocketHandshake& handshake) = 0;

	/**
		Create an empty HTTP request, a imthttp::CHttpRequest. It is called by a thread that may wait.
	*/
	virtual imthttp::IRequestUniquePtr CreateHttpRequest() = 0;

	/**
		Process a complete request. It is called by a thread of the network and must not wait. The answer is given with
		CNetworkServer::SendResponse() or CNetworkServer::FailRequest().
	*/
	virtual void ProcessHttpRequest(imthttp::IRequestUniquePtr&& requestPtr) = 0;

	/**
		Something for the log of the server. It is called by any thread and must not wait.
	*/
	virtual void OnWarning(const QString& message) = 0;
};


} // namespace imtbeast


