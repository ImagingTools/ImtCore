// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


/**
	\namespace imthttp
	\brief Protocol and server layer: HTTP, WebSocket, TCP and UDP

	The \b imthttp module contains the interfaces of the network protocols (requests, responses, protocol engines and
	servlets), the servers and the worker threads that process the requests, the parsing and the streaming of HTTP
	messages and the HTTP clients.

	It does not know what the requests are about: the servlets of the REST API are in \b imtrest, GraphQL is in
	\b imtgql, \b imtclientgql and \b imtservergql. These modules use \b imthttp, never the other way round
	(see Docs/Architecture/CommunicationStack.md).
*/

namespace imthttp
{
	// Namespace for the protocol and server layer
}
