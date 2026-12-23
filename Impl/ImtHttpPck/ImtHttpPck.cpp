// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "ImtHttpPck.h"


// ACF includes
#include <icomp/export.h>


namespace ImtHttpPck
{


I_EXPORT_PACKAGE(
			"ImtHttpPck",
			"Server and protocol component package: HTTP, WebSocket, TCP and UDP",
			IM_PROJECT("\"ImagingTools Core Framework\"") IM_COMPANY("ImagingTools"));

I_EXPORT_COMPONENT(
			HttpFileTransfer,
			"Component for transfering files over http",
			"File Http Transfer");

I_EXPORT_COMPONENT(
			TcpServer,
			"General TCP-server",
			"TCP Connection Server");

I_EXPORT_COMPONENT(
			WebSocketServer,
			"General TCP-server",
			"WebSocket Connection Server");

I_EXPORT_COMPONENT(
			WebSocketProtocolEngine,
			"WebSocket protocol engine",
			"WebSocket Connection Server HTTP REST");

I_EXPORT_COMPONENT(
			HttpProtocolEngine,
			"HTTP protocol engine",
			"TCP Connection Server HTTP REST");

I_EXPORT_COMPONENT(
			HttpBodyPolicyRouter,
			"Chooses the policy of the request body by the path of the request",
			"HTTP REST Request Body Policy Limit Route");

I_EXPORT_COMPONENT(
			HttpDynamicBodyPolicy,
			"Chooses by the size of the request body where to receive it: a small body goes to the memory, a big one to a file, a body that does not fit into the free space of the disk is refused",
			"HTTP REST Request Body Policy Memory File Size Disk Space Limit");

I_EXPORT_COMPONENT(
			WorkerManager,
			"The manager of request handlers factory for multi-thread request server",
			"REST HTTP Handler Request Factory");

I_EXPORT_COMPONENT(
			TcpProtocolEngine,
			"General TCP protocol engine",
			"Tcp Connection Server");

I_EXPORT_COMPONENT(
			UdpServer,
			"UDP-server",
			"UDP Connection Server");


} // namespace ImtHttpPck


