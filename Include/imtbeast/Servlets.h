// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>

// ImtCore includes
#include <imthttp/IProtocolEngine.h>
#include <imthttp/IRequestServlet.h>


namespace imtbeast
{


/**
	What processes the requests. The objects have to live until CConnectionManager::Stop().
*/
struct Servlets
{
	const imthttp::IProtocolEngine* httpProtocolEnginePtr = nullptr;
	const imthttp::IRequestServlet* httpRequestHandlerPtr = nullptr;

	/** Without these two the server refuses WebSocket. */
	const imthttp::IProtocolEngine* webSocketProtocolEnginePtr = nullptr;
	const imthttp::IRequestServlet* webSocketRequestHandlerPtr = nullptr;

	/** Gets the answers of the clients to the requests of the server, optional. */
	const imthttp::IRequestServlet* webSocketClientHandlerPtr = nullptr;

	/** Used for the queries that come over WebSocket. */
	QByteArray productId;
};


} // namespace imtbeast


