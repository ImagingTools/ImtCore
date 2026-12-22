// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <icomp/TMakeComponentWrap.h>
#include <icomp/TModelCompWrap.h>

// ImtCore includes
#include <imthttp/CHttpFileTransfer.h>
#include <imthttp/CTcpServerComp.h>
#include <imthttp/CWebSocketServerComp.h>
#include <imthttp/CWebSocketProtocolEngineComp.h>
#include <imthttp/CHttpProtocolEngineComp.h>
#include <imthttp/CHttpBodyPolicyRouterComp.h>
#include <imthttp/CHttpDynamicBodyPolicyComp.h>
#include <imthttp/CWorkerManagerComp.h>
#include <imthttp/CTcpProtocolEngineComp.h>
#include <imthttp/CUdpServerComp.h>


namespace ImtHttpPck
{


typedef icomp::TMakeComponentWrap<imthttp::CHttpFileTransfer, imtcom::IFileTransfer> HttpFileTransfer;
typedef imthttp::CTcpServerComp TcpServer;
typedef icomp::TModelCompWrap<imthttp::CWebSocketServerComp> WebSocketServer;
typedef imthttp::CWebSocketProtocolEngineComp WebSocketProtocolEngine;
typedef imthttp::CHttpProtocolEngineComp HttpProtocolEngine;
typedef imthttp::CHttpBodyPolicyRouterComp HttpBodyPolicyRouter;
typedef imthttp::CHttpDynamicBodyPolicyComp HttpDynamicBodyPolicy;
typedef imthttp::CWorkerManagerComp WorkerManager;
typedef imthttp::CTcpProtocolEngineComp TcpProtocolEngine;
typedef imthttp::CUdpServerComp UdpServer;


} // namespace ImtHttpPck


