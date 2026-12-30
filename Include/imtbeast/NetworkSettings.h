// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>
#include <QtCore/QStringList>


namespace imtbeast
{


/**
	Limits, threads and times of the network.
*/
struct NetworkSettings
{
	/** Threads of the network, for all connections together. */
	int networkThreads = 4;

	/** Threads that parse the HTTP requests and give them to the servlets. */
	int httpThreads = 8;

	/** Threads that read the bodies of the streamed responses: slow ones do not stop the requests of the others. */
	int bodyThreads = 8;

	/** The connections over the limit are closed at once. */
	int connectionsLimit = 10000;

	/** A bigger WebSocket message closes the connection with the code 1009. */
	qint64 maxMessageSize = 16 * 1024 * 1024;

	/**
		A client is disconnected if more WebSocket data wait behind the message that is being sent: it does not read them. One waiting
		message can be bigger.
	*/
	qint64 sendQueueLimit = 16 * 1024 * 1024;

	/** The clients of WebSocket are asked if they are alive, in milliseconds. */
	int webSocketPingMs = 5000;

	/** See imthttp::CConnectionTimeoutConfig. */
	int requestInactivityMs = 30000;
	int keepAliveMs = 15000;
	int requestProcessingMs = 0;

	QStringList webSocketSubprotocols;

	/** The sites whose pages may open a WebSocket. Empty: all sites. */
	QByteArrayList allowedOrigins;

	/**
		Compress the WebSocket messages for the clients that support it (permessage-deflate, RFC 7692). Off: Beast has the correction of
		CVE-2018-25032, damaged memory in deflate, since Boost 1.81, and 3rdParty has 1.75.
	*/
	bool isCompressionEnabled = false;
};


} // namespace imtbeast


