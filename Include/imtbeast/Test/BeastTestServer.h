// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <functional>
#include <memory>

// Qt includes
#include <QtCore/QCoreApplication>
#include <QtNetwork/QTcpServer>
#include <QtNetwork/QTcpSocket>

// ACF includes
#include <icomp/TSimComponentWrap.h>

// ImtCore includes
#include <imtbeast/CBeastServerComp.h>
#include <imtcom/CServerConnectionInterfaceParamComp.h>
#include <imthttp/CHttpProtocolEngineComp.h>
#include <imthttp/CWebSocketProtocolEngineComp.h>
#include <imthttp/Test/TSimModelComponentPtr.h>

// Local includes
#include "CHttpTestServletComp.h"
#include "CWebSocketTestServletComp.h"


/**
	The server of the tests on a free port of the local host.
*/
struct BeastTestServer
{
	typedef std::function<void(BeastTestServer& server)> Setup;
	typedef TSimModelComponentPtr<imtbeast::CBeastServerComp> ServerPtr;
	typedef icomp::TSimComponentWrap<icomp::TModelCompWrap<imtbeast::CBeastServerComp>> Server;

	explicit BeastTestServer(const Setup& setup = Setup())
	{
		port = FindFreePort();

		if (setup){
			setup(*this);
		}

		httpEngine->InitComponent();
		webSocketEngine->InitComponent();
		httpServlet->InitComponent();
		webSocketServlet->InitComponent();
		connection->SetIntAttr("DefaultHttpPort", port);
		connection->SetIntAttr("DefaultWebSocketPort", (webSocketPort > 0) ? webSocketPort : port);
		connection->InitComponent();

		GetServer().SetBoolAttr("StartServerOnCreate", true);
		// Without a request of the firewall
		GetServer().SetBoolAttr("AllowUnencryptedRemoteConnections", false);
		GetServer().SetIdAttr("ProductId", "Test");
		GetServer().SetRef("HttpProtocolEngine", httpEngine);
		if (requestHandlerSetter){
			requestHandlerSetter();
		}
		else{
			GetServer().SetRef("HttpRequestHandler", httpServlet);
		}
		GetServer().SetRef("WebSocketProtocolEngine", webSocketEngine);
		GetServer().SetRef("WebSocketRequestHandler", webSocketServlet);
		GetServer().SetRef("ServerInterface", connection);
		GetServer().InitComponent();

		if (isApplicationReady){
			// The connections are accepted from the event loop on
			QCoreApplication::processEvents();
		}
	}

	static int FindFreePort()
	{
		QTcpServer freePort;

		return freePort.listen(QHostAddress::LocalHost, 0) ? freePort.serverPort() : 0;
	}

	Server& GetServer() const
	{
		return serverPtr->GetImpl();
	}

	/** Destroy the server component, as the end of a program does. */
	void Destroy()
	{
		serverPtr.reset();
	}

	bool IsListening() const
	{
		return GetServer().GetServerStatus() == imtcom::IServer::SS_LISTENING;
	}

	/** Send a request to the client, as the subscription manager of a server does. */
	bool SendToClient(const QByteArray& clientId, const QByteArray& data)
	{
		imthttp::ConstRequestPtr requestPtr(webSocketEngine->CreateRequestForSend(
					*webSocketServlet, 0, "{\"type\":\"query\",\"id\":\"q\",\"payload\":\"" + data + "\"}", QByteArray()).PopInterfacePtr());

		return GetServer().SendRequest(clientId, requestPtr);
	}

	/** Set by the setup for another handler than httpServlet. */
	std::function<void()> requestHandlerSetter;
	int port = 0;
	/** Set by the setup for a port of its own. */
	int webSocketPort = 0;
	/** Set to false by the setup for a server whose application is still being created. */
	bool isApplicationReady = true;
	icomp::TSimSharedComponentPtr<imthttp::CHttpProtocolEngineComp> httpEngine;
	icomp::TSimSharedComponentPtr<imthttp::CWebSocketProtocolEngineComp> webSocketEngine;
	icomp::TSimSharedComponentPtr<CHttpTestServletComp> httpServlet;
	icomp::TSimSharedComponentPtr<CWebSocketTestServletComp> webSocketServlet;
	TSimModelComponentPtr<imtcom::CServerConnectionInterfaceParamComp> connection;
	std::unique_ptr<ServerPtr> serverPtr = std::make_unique<ServerPtr>();
};


