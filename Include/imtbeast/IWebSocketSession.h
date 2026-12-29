// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QByteArray>


namespace imtbeast
{


/**
	Receiver of the messages of one WebSocket connection. It is called by the threads of the network, one call at a time, and must not wait.
*/
class IWebSocketSession
{
public:
	virtual ~IWebSocketSession() = default;

	/**
		\return	\c false to get no more messages until CNetworkServer::ResumeReading() is called.
	*/
	virtual bool OnMessage(const QByteArray& message) = 0;

	/**
		The connection is closed. It is the last call.
	*/
	virtual void OnClosed() = 0;
};

typedef std::shared_ptr<IWebSocketSession> WebSocketSessionPtr;


} // namespace imtbeast


