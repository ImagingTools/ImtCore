// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <atomic>
#include <functional>
#include <memory>

// Qt includes
#include <QtCore/QCoreApplication>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QMutex>
#include <QtCore/QThread>
#include <QtNetwork/QTcpServer>
#include <QtNetwork/QTcpSocket>
#include <QtWebSockets/QWebSocket>

// ACF includes
#include <icomp/TSimComponentWrap.h>

// ImtCore includes
#include <imtbeast/CBeastServerComp.h>
#include <imtcom/CServerConnectionInterfaceParamComp.h>
#include <imthttp/CHttpProtocolEngineComp.h>
#include <imthttp/CHttpRequest.h>
#include <imthttp/CWebSocketProtocolEngineComp.h>
#include <imthttp/CWebSocketRequest.h>
#include <imthttp/IRequestServlet.h>
#include <imthttp/Test/TSimModelComponentPtr.h>


/**
	Servlet that remembers the subscriptions as the publishers do, until their requests are destroyed: by raw pointers under its mutex. So
	a request that is destroyed without telling it, or used after that, is an access to freed memory here as in a real publisher.
*/
class CWebSocketTestServletComp:
			public icomp::CComponentBase,
			virtual public imthttp::IRequestServlet,
			virtual public imthttp::IRequestEventHandler
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CWebSocketTestServletComp);
		I_REGISTER_INTERFACE(imthttp::IRequestServlet);
	I_END_COMPONENT;

	// reimplemented (imthttp::IRequestServlet)
	bool IsCommandSupported(const QByteArray& /*commandId*/) const override
	{
		return true;
	}

	imthttp::ConstResponsePtr ProcessRequest(const imthttp::IRequest& request, const QByteArray& /*subCommandId*/) const override
	{
		auto* requestPtr = const_cast<imthttp::CWebSocketRequest*>(dynamic_cast<const imthttp::CWebSocketRequest*>(&request));
		if (requestPtr == nullptr){
			// A query that came over WebSocket
			return imthttp::ConstResponsePtr(request.GetProtocolEngine().CreateResponse(
						request, imthttp::IProtocolEngine::SC_OK, "{\"data\":\"" + request.GetBody() + "\"}", "application/json").PopInterfacePtr());
		}

		if (processingMs > 0){
			QThread::msleep(processingMs);
		}

		if (requestPtr->GetBody().contains("\"throw\"")){
			throw std::runtime_error("test");
		}

		QMutexLocker locker(&m_mutex);

		m_messages.append(requestPtr->GetQueryId());
		m_threads.insert(QThread::currentThread());

		switch (requestPtr->GetMethodType()){
		case imthttp::CWebSocketRequest::MT_CONNECTION_INIT:
			m_clientIds.append(requestPtr->GetClientId());
			return imthttp::ConstResponsePtr(request.GetProtocolEngine().CreateResponse(
						request, imthttp::IProtocolEngine::SC_OK, R"({"type":"connection_ack","payload":"ack"})", QByteArray()).PopInterfacePtr());
		case imthttp::CWebSocketRequest::MT_START:
		case imthttp::CWebSocketRequest::MT_SUBSCRIBE:
			requestPtr->RegisterRequestEventHandler(const_cast<CWebSocketTestServletComp*>(this));
			m_subscriptions.append(requestPtr);
			break;
		default:
			break;
		}

		return {};
	}

	// reimplemented (imthttp::IRequestEventHandler)
	void OnRequestDestroyed(imthttp::IRequest* requestPtr) override
	{
		QMutexLocker locker(&m_mutex);

		m_subscriptions.removeIf([requestPtr](const imthttp::CWebSocketRequest* subscriptionPtr){
			return static_cast<const imthttp::IRequest*>(subscriptionPtr) == requestPtr;
		});
	}

	int GetSubscriptionCount() const
	{
		QMutexLocker locker(&m_mutex);

		return int(m_subscriptions.size());
	}

	QByteArray GetRequestId(int index) const
	{
		QMutexLocker locker(&m_mutex);

		return index < m_subscriptions.size() ? m_subscriptions[index]->GetRequestId() : QByteArray();
	}

	bool IsClientKnown(const QByteArray& clientId) const
	{
		QMutexLocker locker(&m_mutex);

		return m_clientIds.contains(clientId);
	}

	QByteArrayList GetMessages() const
	{
		QMutexLocker locker(&m_mutex);

		return m_messages;
	}

	int GetThreadCount() const
	{
		QMutexLocker locker(&m_mutex);

		return int(m_threads.size());
	}

	/** Send data to the subscriptions as the publishers do: under the mutex. */
	int Publish(const imthttp::IResponseDispatcher& dispatcher, const QByteArray& data, int index = -1) const
	{
		QMutexLocker locker(&m_mutex);

		int retVal = 0;
		for (int i = 0; i < m_subscriptions.size(); ++i){
			if ((index >= 0) && (index != i)){
				continue;
			}

			const imthttp::CWebSocketRequest& request = *m_subscriptions[i];
			const QByteArray body = "{\"type\":\"next\",\"id\":\"" + request.GetQueryId() + "\",\"payload\":\"" + data + "\"}";
			imthttp::ConstResponsePtr responsePtr(request.GetProtocolEngine().CreateResponse(
						request, imthttp::IProtocolEngine::SC_OK, body, QByteArray()).PopInterfacePtr());
			if (dispatcher.SendResponse(request.GetRequestId(), responsePtr)){
				++retVal;
			}
		}

		return retVal;
	}

	std::atomic<int> processingMs{0};

private:
	mutable QMutex m_mutex;
	mutable QList<const imthttp::CWebSocketRequest*> m_subscriptions;
	mutable QByteArrayList m_clientIds;
	mutable QByteArrayList m_messages;
	mutable QSet<QThread*> m_threads;
};


/**
	Servlet of HTTP. It answers at once with the function of the test, or takes the request as a worker manager does.
*/
class CHttpTestServletComp:
			public icomp::CComponentBase,
			virtual public imthttp::IRequestServlet
{
public:
	typedef icomp::CComponentBase BaseClass;
	typedef std::function<imthttp::ConstResponsePtr(const imthttp::CHttpRequest& request)> Handler;

	I_BEGIN_COMPONENT(CHttpTestServletComp);
		I_REGISTER_INTERFACE(imthttp::IRequestServlet);
	I_END_COMPONENT;

	~CHttpTestServletComp()
	{
		qDeleteAll(m_takenRequests);
	}

	// reimplemented (imthttp::IRequestServlet)
	bool IsCommandSupported(const QByteArray& /*commandId*/) const override
	{
		return true;
	}

	imthttp::ConstResponsePtr ProcessRequest(const imthttp::IRequest& request, const QByteArray& /*subCommandId*/) const override
	{
		const auto& httpRequest = dynamic_cast<const imthttp::CHttpRequest&>(request);
		if (httpRequest.GetCommandId() == "/taken"){
			QMutexLocker locker(&m_mutex);

			m_takenRequests.append(&request);

			return {};
		}

		if (handler){
			return handler(httpRequest);
		}

		return CreateResponse(request, request.GetCommandId() + "|" + request.GetBody());
	}

	static imthttp::ConstResponsePtr CreateResponse(const imthttp::IRequest& request, const QByteArray& body)
	{
		return imthttp::ConstResponsePtr(request.GetProtocolEngine().CreateResponse(
					request, imthttp::IProtocolEngine::SC_OK, body, "text/plain").PopInterfacePtr());
	}

	QList<const imthttp::IRequest*> GetTakenRequests() const
	{
		QMutexLocker locker(&m_mutex);

		return m_takenRequests;
	}

	Handler handler;

private:
	mutable QMutex m_mutex;
	mutable QList<const imthttp::IRequest*> m_takenRequests;
};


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
		GetServer().SetRef("HttpRequestHandler", httpServlet);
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


struct WebSocketTestClient
{
	explicit WebSocketTestClient(int port, const QByteArray& scheme = "ws")
	{
		QObject::connect(&socket, &QWebSocket::textMessageReceived, &socket, [this](const QString& message){
			// Not the keep-alive of the server
			if (!message.contains(QStringLiteral("\"ka\""))){
				messages.append(message);
				payloads.append(QJsonDocument::fromJson(message.toUtf8()).object().value(QStringLiteral("payload")).toString());
			}
		});
		QObject::connect(&socket, &QWebSocket::sslErrors, &socket, [this](const QList<QSslError>& /*errors*/){ socket.ignoreSslErrors(); });
		socket.open(QUrl(QStringLiteral("%1://127.0.0.1:%2/Test/wssub").arg(QString::fromLatin1(scheme)).arg(port)));
	}

	bool IsConnected() const
	{
		return socket.state() == QAbstractSocket::ConnectedState;
	}

	void Send(const QString& type, const QString& id)
	{
		socket.sendTextMessage(QStringLiteral(R"({"type":"%1","id":"%2"})").arg(type, id));
	}

	void Init(const QString& clientId)
	{
		socket.sendTextMessage(QStringLiteral(R"({"type":"connection_init","clientid":"%1"})").arg(clientId));
	}

	QWebSocket socket;
	QStringList messages;
	QStringList payloads;
};


