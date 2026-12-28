// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CTcpServerConnectionTest.h"
#include "SslTestComponents.h"
#include "TSimModelComponentPtr.h"


// STL includes
#include <atomic>
#include <memory>
#include <vector>
#include <thread>

// Qt includes
#include <QtCore/QElapsedTimer>
#include <QtCore/QMutex>
#include <QtCore/QMutexLocker>
#include <QtCore/QThread>
#include <QtNetwork/QHostAddress>
#include <QtNetwork/QTcpServer>
#include <QtNetwork/QTcpSocket>

// ACF includes
#include <icomp/CComponentBase.h>
#include <icomp/TSimComponentWrap.h>
#include <iser/CMemoryReadArchive.h>
#include <iser/CMemoryWriteArchive.h>
#include <istd/CChangeNotifier.h>

// ImtCore includes
#include <imtcom/CServerConnectionInterfaceParamComp.h>
#include <imthttp/CHttpProtocolEngineComp.h>
#include <imthttp/CHttpRequest.h>
#include <imthttp/CMultiThreadServer.h>
#include <imthttp/CHttpResponse.h>
#include <imthttp/CTcpServerComp.h>
#include <imthttp/IHttpRequestBodyPolicy.h>
#include <imthttp/IHttpRequestBodySink.h>
#include <imthttp/IRequestServlet.h>
#include <imthttp/IResponseDispatcher.h>


namespace
{


constexpr qint64 s_mebibyte = 1024 * 1024;


/**
	Servlet that does not answer: it keeps the requests until the test answers them, so the test decides how long a request is handled.
	It is called in the threads of the connections, so the list of the requests is guarded.
*/
class CHoldingServletComp:
			public icomp::CComponentBase,
			virtual public imthttp::IRequestServlet
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CHoldingServletComp);
		I_REGISTER_INTERFACE(imthttp::IRequestServlet);
	I_END_COMPONENT;

	struct SHeldRequest
	{
		const imthttp::IRequest* requestPtr = nullptr;
		QByteArray requestId;
		QByteArray path;
		qint64 bodySize = 0;
	};

	~CHoldingServletComp()
	{
		// The requests that the test did not answer: the server is already stopped, nobody uses them
		for (const SHeldRequest& held : m_held){
			delete held.requestPtr;
		}
	}

	QList<SHeldRequest> GetHeld() const
	{
		QMutexLocker lock(&m_mutex);

		return m_held;
	}

	QList<SHeldRequest> TakeHeld()
	{
		QMutexLocker lock(&m_mutex);

		const QList<SHeldRequest> retVal = m_held;
		m_held.clear();

		return retVal;
	}

	// reimplemented (imthttp::IRequestServlet)
	bool IsCommandSupported(const QByteArray& /*commandId*/) const override
	{
		return true;
	}

	imthttp::ConstResponsePtr ProcessRequest(const imthttp::IRequest& request, const QByteArray& /*subCommandId*/) const override
	{
		SHeldRequest held;
		held.requestPtr = &request;
		held.requestId = request.GetRequestId();
		held.path = request.GetCommandId();

		const imthttp::CHttpRequest* httpRequestPtr = dynamic_cast<const imthttp::CHttpRequest*>(&request);
		if (httpRequestPtr != nullptr){
			held.bodySize = httpRequestPtr->GetBody().size();
		}

		QMutexLocker lock(&m_mutex);
		m_held.append(held);

		return {};
	}

private:
	mutable QMutex m_mutex;
	mutable QList<SHeldRequest> m_held;
};


/**
	Receiver of a body that works slowly (it takes \c bytesPerSecond): it counts the bytes that it has processed. The socket is read
	in the thread of the connection by the same code that gives the body to the receiver, so the reading must keep pace with it.
*/
class CSlowBodySink: virtual public imthttp::IHttpRequestBodySink
{
public:
	CSlowBodySink(const std::shared_ptr<std::atomic<qint64>>& processedSizePtr, qint64 bytesPerSecond)
		:m_processedSizePtr(processedSizePtr),
		m_bytesPerSecond(bytesPerSecond)
	{
	}

	// reimplemented (imthttp::IHttpRequestBodySink)
	bool Write(const char* /*data*/, qint64 size) override
	{
		QThread::usleep(static_cast<unsigned long>(size * 1000000 / m_bytesPerSecond));

		*m_processedSizePtr += size;

		return true;
	}

	bool Finish() override
	{
		return true;
	}

	void Abort() override
	{
	}

private:
	std::shared_ptr<std::atomic<qint64>> m_processedSizePtr;
	qint64 m_bytesPerSecond;
};


/**
	Policy that gives the body of a request (if it has one) to the slow receiver, the request without a body is received to the memory.
*/
class CSlowBodyPolicyComp:
			public icomp::CComponentBase,
			virtual public imthttp::IHttpRequestBodyPolicy
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CSlowBodyPolicyComp);
		I_REGISTER_INTERFACE(imthttp::IHttpRequestBodyPolicy);
	I_END_COMPONENT;

	qint64 GetProcessedSize() const
	{
		return *m_processedSizePtr;
	}

	// reimplemented (imthttp::IHttpRequestBodyPolicy)
	BodyDecision DecideBody(const imthttp::CHttpRequest& requestHead) const override
	{
		BodyDecision decision;

		if (requestHead.GetHeaderValue("content-length").toLongLong() > 0){
			decision.mode = BM_STREAM;
			decision.maxBodySize = 0;
			decision.sinkPtr = std::make_shared<CSlowBodySink>(m_processedSizePtr, 32 * s_mebibyte);
		}

		return decision;
	}

private:
	std::shared_ptr<std::atomic<qint64>> m_processedSizePtr = std::make_shared<std::atomic<qint64>>(0);
};


typedef icomp::TSimSharedComponentPtr<CHoldingServletComp> Servlet;
typedef icomp::TSimSharedComponentPtr<CSlowBodyPolicyComp> SlowBodyPolicy;
typedef icomp::TSimSharedComponentPtr<imthttp::CHttpProtocolEngineComp> Engine;
// A model, as the package of the component makes it: the server follows the changes of its port
typedef TSimModelComponentPtr<imtcom::CServerConnectionInterfaceParamComp> Connection;
typedef TSimModelComponentPtr<CTestSslParamsComp> SslParams;
typedef icomp::TSimSharedComponentPtr<CTestSslManagerComp> SslManager;
typedef icomp::TSimComponentWrap<imthttp::CTcpServerComp> TcpServer;


int FindFreePort()
{
	QTcpServer server;
	if (!server.listen(QHostAddress::LocalHost, 0)){
		return 0;
	}

	return server.serverPort();
}


/**
	The server of the real components, it is created as the container of the components does: the attributes and the references are set,
	then the components are created. The members are destroyed in the reverse order, so the server (and its threads) goes first.
*/
struct SServer
{
	/**
		\param hasSslSettings	the server gets the SSL settings (a model) and their manager, the encryption is off.
	*/
	explicit SServer(int threadsLimit, bool isSlowBody = false, bool startOnCreate = true, bool hasSslSettings = false, int connectionsLimit = 10000)
	{
		port = FindFreePort();

		servlet->InitComponent();

		if (isSlowBody){
			bodyPolicy->InitComponent();
			engine->SetRef("BodyPolicy", bodyPolicy);
		}

		engine->InitComponent();

		connection->SetIntAttr("DefaultHttpPort", port);
		connection->InitComponent();

		if (hasSslSettings){
			sslParams->InitComponent();
			sslManager->InitComponent();

			server.SetRef("SslConfiguration", sslParams);
			server.SetRef("SslConfigurationManager", sslManager);
		}

		server.SetIntAttr("ThreadsLimit", threadsLimit);
		server.SetIntAttr("ConnectionsLimit", connectionsLimit);
		server.SetBoolAttr("StartServerOnCreate", startOnCreate);
		server.SetRef("RequestHandler", servlet);
		server.SetRef("ProtocolEngine", engine);
		server.SetRef("ServerInterface", connection);
		server.InitComponent();
	}

	/**
		Change the SSL settings: the encryption is on or off. The server is told about it only if \c isNotified, otherwise it finds it out
		when it is started again.
	*/
	void SetSecure(bool isSecure, bool isNotified = true)
	{
		if (isNotified){
			istd::CChangeNotifier notifier(&*sslParams);

			sslParams->enableParam.SetEnabled(isSecure);
		}
		else{
			sslParams->enableParam.SetEnabled(isSecure);
		}
	}

	bool IsListening() const
	{
		const imtcom::IServer* serverPtr = &server;

		return (port != 0) && (serverPtr->GetServerStatus() == imtcom::IServer::SS_LISTENING);
	}

	/**
		The threads of the connections that still run.
	*/
	int GetRunningThreadCount() const
	{
		int retVal = 0;
		for (const QThread* threadPtr : server.findChildren<QThread*>()){
			if (threadPtr->isRunning()){
				++retVal;
			}
		}

		return retVal;
	}

	/**
		Answer all requests that the servlet keeps with \c 200, the body of the response is the path of the request.
	*/
	int RespondToHeld(int bodySize = -1)
	{
		const QList<CHoldingServletComp::SHeldRequest> heldList = servlet->TakeHeld();

		for (const CHoldingServletComp::SHeldRequest& held : heldList){
			const QByteArray body = (bodySize >= 0) ? QByteArray(bodySize, 'x') : held.path;

			imthttp::ConstResponsePtr responsePtr(engine->CreateResponse(*held.requestPtr, imthttp::IProtocolEngine::SC_OK, body, QByteArrayLiteral("text/plain")).PopInterfacePtr());

			imthttp::IResponseDispatcher* dispatcherPtr = &server;
			dispatcherPtr->SendResponse(held.requestId, responsePtr);

			// The owner of the request frees it after the response, as the worker manager does
			delete held.requestPtr;
		}

		return int(heldList.size());
	}

	int port = 0;
	Servlet servlet;
	SlowBodyPolicy bodyPolicy;
	Engine engine;
	Connection connection;
	SslParams sslParams;
	SslManager sslManager;
	TcpServer server;
};


/**
	Client on a raw socket: the test controls what and when is sent.
*/
class CClient
{
public:
	CClient()
	{
		QObject::connect(&m_socket, &QTcpSocket::readyRead, &m_socket, [this](){
			if (m_isReading){
				m_received.append(m_socket.readAll());
			}
		});
	}

	/**
		A client that does not read: the responses stay in the buffers of the connection.
	*/
	void SetReading(bool isReading)
	{
		m_isReading = isReading;

		if (m_isReading && (m_socket.bytesAvailable() > 0)){
			m_received.append(m_socket.readAll());
		}
	}

	void SendRaw(const QByteArray& data)
	{
		m_socket.write(data);
	}

	bool Connect(int port)
	{
		m_socket.connectToHost(QHostAddress::LocalHost, quint16(port));

		return m_socket.waitForConnected(5000);
	}

	void SendGet(const QByteArray& path)
	{
		m_socket.write("GET " + path + " HTTP/1.1\r\nHost: test\r\n\r\n");
	}

	void Disconnect()
	{
		m_socket.disconnectFromHost();
	}

	QTcpSocket& GetSocket()
	{
		return m_socket;
	}

	int GetResponseCount() const
	{
		return int(m_received.count("HTTP/1.1 200"));
	}

	const QByteArray& GetReceived() const
	{
		return m_received;
	}

private:
	QTcpSocket m_socket;
	QByteArray m_received;
	bool m_isReading = true;
};


/**
	Sends a request with a big body in parts, as fast as the connection takes it, and counts how much has left the buffer of the client.
	The head and the body are not given to the socket at once: the memory of the test does not depend on the size of the body either.
*/
class CBigUpload
{
public:
	CBigUpload(QTcpSocket& socket, const QByteArray& path, qint64 bodySize)
		:m_socket(socket),
		m_head("PUT " + path + " HTTP/1.1\r\nHost: test\r\nContent-Length: " + QByteArray::number(bodySize) + "\r\n\r\n"),
		m_bodySize(bodySize),
		m_part(256 * 1024, 'x')
	{
	}

	/**
		Give the socket the next parts of the request while it has less than 1 MiB of unsent data.
	*/
	void Pump()
	{
		if (!m_isHeadQueued){
			m_socket.write(m_head);
			m_isHeadQueued = true;
		}

		while ((m_queuedBody < m_bodySize) && (m_socket.bytesToWrite() < s_mebibyte)){
			const qint64 size = qMin<qint64>(m_part.size(), m_bodySize - m_queuedBody);

			m_socket.write(m_part.constData(), size);
			m_queuedBody += size;
		}
	}

	/**
		Number of bytes that the socket of the client has passed to the network.
	*/
	qint64 GetSentSize() const
	{
		const qint64 queued = (m_isHeadQueued ? m_head.size() : 0) + m_queuedBody;

		return queued - m_socket.bytesToWrite();
	}

	qint64 GetTotalSize() const
	{
		return m_head.size() + m_bodySize;
	}

	bool IsAllSent() const
	{
		return GetSentSize() >= GetTotalSize();
	}

private:
	QTcpSocket& m_socket;
	QByteArray m_head;
	qint64 m_bodySize;
	QByteArray m_part;
	qint64 m_queuedBody = 0;
	bool m_isHeadQueued = false;
};


/**
	Collects the warnings of Qt about threads while it lives. The messages go on to the previous handler.
*/
class CThreadWarningCatcher
{
public:
	CThreadWarningCatcher()
	{
		s_messages.clear();
		s_previousHandler = qInstallMessageHandler(&CThreadWarningCatcher::HandleMessage);
	}

	~CThreadWarningCatcher()
	{
		qInstallMessageHandler(s_previousHandler);
	}

	QStringList GetMessages() const
	{
		QMutexLocker lock(&s_mutex);

		return s_messages;
	}

private:
	static void HandleMessage(QtMsgType type, const QMessageLogContext& context, const QString& message)
	{
		if ((type != QtDebugMsg) && (type != QtInfoMsg) && (message.contains(QStringLiteral("QThread")) || message.contains(QStringLiteral("different thread")))){
			QMutexLocker lock(&s_mutex);
			s_messages.append(message);
		}

		if (s_previousHandler != nullptr){
			s_previousHandler(type, context, message);
		}
	}

private:
	static QMutex s_mutex;
	static QStringList s_messages;
	static QtMessageHandler s_previousHandler;
};


QMutex CThreadWarningCatcher::s_mutex;
QStringList CThreadWarningCatcher::s_messages;
QtMessageHandler CThreadWarningCatcher::s_previousHandler = nullptr;


} // namespace


// While the first request is handled, the client sends 32 MiB of the next one. Qt does not limit the read buffer by default,
// so before the limit the server took all the data into its memory at once, even though nobody read them.
void CTcpServerConnectionTest::ReadBufferIsLimitedWhileRequestIsHandledTest()
{
	SServer server(5);
	QVERIFY(server.IsListening());

	CClient client;
	QVERIFY(client.Connect(server.port));

	client.SendGet("/first");
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetHeld().size(), 1, 5000);

	CBigUpload upload(client.GetSocket(), "/second", 32 * s_mebibyte);

	// The server does not read the data of the next request, so the client cannot pass them all to the network
	QElapsedTimer timer;
	timer.start();
	while ((timer.elapsed() < 2000) && !upload.IsAllSent()){
		upload.Pump();
		QTest::qWait(5);
	}

	const qint64 sentSize = upload.GetSentSize();
	QVERIFY2(sentSize < 24 * s_mebibyte, qPrintable(QStringLiteral("The client has sent %1 of %2 bytes while the request is handled").arg(sentSize).arg(upload.GetTotalSize())));

	// The first request is not finished, the next one is not received
	QCOMPARE(server.servlet->GetHeld().size(), 1);
	QCOMPARE(server.servlet->GetHeld().first().path, QByteArray("/first"));
}


// The limit is removed with the response: the held data of the next request are received completely and without damage
void CTcpServerConnectionTest::NextRequestIsReceivedAfterResponseTest()
{
	SServer server(5);
	QVERIFY(server.IsListening());

	CClient client;
	QVERIFY(client.Connect(server.port));

	client.SendGet("/first");
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetHeld().size(), 1, 5000);

	const qint64 bodySize = 32 * s_mebibyte;
	CBigUpload upload(client.GetSocket(), "/second", bodySize);

	QElapsedTimer timer;
	timer.start();
	while ((timer.elapsed() < 500) && !upload.IsAllSent()){
		upload.Pump();
		QTest::qWait(5);
	}

	QCOMPARE(server.RespondToHeld(), 1);

	// The client goes on sending, the server receives the whole body
	timer.restart();
	while ((timer.elapsed() < 30000) && (server.servlet->GetHeld().isEmpty())){
		upload.Pump();
		QTest::qWait(5);
	}

	const QList<CHoldingServletComp::SHeldRequest> heldList = server.servlet->GetHeld();
	QCOMPARE(heldList.size(), 1);
	QCOMPARE(heldList.first().path, QByteArray("/second"));
	QCOMPARE(heldList.first().bodySize, bodySize);

	QCOMPARE(server.RespondToHeld(), 1);
	QTRY_COMPARE_WITH_TIMEOUT(client.GetResponseCount(), 2, 5000);
}


// After the response the limit of the read buffer is removed. The socket is read by the same thread that gives the body to the receiver,
// so Qt must not take the data far ahead of it: the client can pass to the network only what the receiver has processed, plus the buffers
// of the network. If the data piled up in the memory of the server, the client would send all the body long before the receiver gets it.
void CTcpServerConnectionTest::SocketIsReadAsFastAsBodyIsReceivedTest()
{
	SServer server(5, true);
	QVERIFY(server.IsListening());

	CClient client;
	QVERIFY(client.Connect(server.port));

	client.SendGet("/first");
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetHeld().size(), 1, 5000);
	QCOMPARE(server.RespondToHeld(), 1);

	// The request is finished, the limit is removed
	QTRY_COMPARE_WITH_TIMEOUT(client.GetResponseCount(), 1, 5000);

	const qint64 bodySize = 64 * s_mebibyte;
	CBigUpload upload(client.GetSocket(), "/upload", bodySize);

	QElapsedTimer timer;
	timer.start();
	while ((timer.elapsed() < 60000) && !upload.IsAllSent()){
		upload.Pump();
		QTest::qWait(1);
	}
	QVERIFY(upload.IsAllSent());

	const qint64 processedSize = server.bodyPolicy->GetProcessedSize();
	QVERIFY2(processedSize >= bodySize - 24 * s_mebibyte, qPrintable(QStringLiteral("The client has sent the whole body (%1 MiB), but the receiver has processed only %2 MiB: the server has taken the data ahead of the processing")
				.arg(bodySize / s_mebibyte).arg(processedSize / s_mebibyte)));

	// The whole body is received and the request is answered
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetHeld().size(), 1, 30000);
	QCOMPARE(server.servlet->GetHeld().first().path, QByteArray("/upload"));
	QCOMPARE(server.bodyPolicy->GetProcessedSize(), bodySize);

	QCOMPARE(server.RespondToHeld(), 1);
	QTRY_COMPARE_WITH_TIMEOUT(client.GetResponseCount(), 2, 5000);
}


// A client that does not read its responses sends many requests at once (pipelining). The next request is not handled before the
// response to the previous one is delivered to the network, otherwise the responses pile up in the memory of the server.
void CTcpServerConnectionTest::PipelinedRequestsWaitForResponseToBeDeliveredTest()
{
	SServer server(5);
	QVERIFY(server.IsListening());

	CClient client;
	QVERIFY(client.Connect(server.port));

	client.GetSocket().setReadBufferSize(64 * 1024);
	client.SetReading(false);

	const int requestCount = 30;
	const int bodySize = int(2 * s_mebibyte);

	QByteArray requests;
	for (int i = 0; i < requestCount; ++i){
		requests += "GET /r" + QByteArray::number(i) + " HTTP/1.1\r\nHost: test\r\n\r\n";
	}
	client.SendRaw(requests);

	int respondedCount = 0;
	QElapsedTimer timer;
	timer.start();
	while (timer.elapsed() < 2000){
		respondedCount += server.RespondToHeld(bodySize);
		QTest::qWait(10);
	}

	// The buffers of the network take only a few responses, the others wait for the client
	QVERIFY2(respondedCount <= 12, qPrintable(QStringLiteral("The server has handled %1 of %2 requests (%3 MiB of responses) while the client reads nothing")
				.arg(respondedCount).arg(requestCount).arg(respondedCount * bodySize / s_mebibyte)));

	// The client reads again: all requests are served in their order
	client.SetReading(true);

	timer.restart();
	while ((timer.elapsed() < 30000) && (respondedCount < requestCount)){
		respondedCount += server.RespondToHeld(bodySize);
		QTest::qWait(10);
	}

	QCOMPARE(respondedCount, requestCount);
	QTRY_COMPARE_WITH_TIMEOUT(client.GetResponseCount(), requestCount, 30000);
}


// The server serves one connection at a time, the other connections wait for it. When a connection is closed, the next one is served.
// The disconnection of such a connection must not break the threads (the warnings of Qt are checked).
// The clients above the limit take nothing of the server: they wait in the queue of the system
void CTcpServerConnectionTest::ConnectionsAboveTheLimitAreNotAcceptedTest()
{
	SServer server(1, false, true, false, 2);
	QVERIFY(server.IsListening());

	imthttp::CMultiThreadServer* tcpServerPtr = server.server.findChild<imthttp::CMultiThreadServer*>();
	QVERIFY(tcpServerPtr != nullptr);

	// The signal comes after every accepted connection
	int acceptedCount = 0;
	connect(tcpServerPtr, &QTcpServer::newConnection, tcpServerPtr, [&acceptedCount](){ ++acceptedCount; });

	const int clientCount = 20;
	std::vector<std::unique_ptr<CClient>> clients;
	for (int index = 0; index < clientCount; ++index){
		clients.push_back(std::make_unique<CClient>());
		QVERIFY(clients.back()->Connect(server.port));
		clients.back()->SendGet("/c" + QByteArray::number(index));
	}
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetHeld().size(), 2, 5000);
	QTest::qWait(300);
	QCOMPARE(acceptedCount, 2);
	QCOMPARE(tcpServerPtr->GetConnectionCount(), 2);

	// Every closed connection lets the next one in, all of them are served
	for (int index = 0; index < clientCount; ++index){
		const auto isAnswered = [&server, &clients, index](){
			server.RespondToHeld();

			return clients[index]->GetResponseCount() == 1;
		};
		QTRY_VERIFY_WITH_TIMEOUT(isAnswered(), 5000);
		QVERIFY(tcpServerPtr->GetConnectionCount() <= 2);
		clients[index]->Disconnect();
	}
	QCOMPARE(acceptedCount, clientCount);
}


// The server compares the ID of each response with the ID of the current request of every connection. The connections set their ID in
// their own threads: without a lock a response sent at this moment reads freed memory, which ends the process sooner or later.
void CTcpServerConnectionTest::ResponsesFromManyThreadsTest()
{
	constexpr int clientCount = 32;
	constexpr int workerCount = 4;
	constexpr int lateWorkerCount = 6;
	constexpr int duration = 3000;
	constexpr int timeout = 30000;

	SServer server(clientCount);
	QVERIFY(server.IsListening());

	std::atomic<bool> isStopping(false);
	std::atomic<int> servedClientCount(0);
	std::atomic<int> responseCount(0);
	std::atomic<int> failureCount(0);

	std::vector<std::thread> workers;
	for (int i = 0; i < workerCount; ++i){
		workers.emplace_back([&server, &isStopping](){
			while (!isStopping){
				if (server.RespondToHeld() == 0){
					std::this_thread::yield();
				}
			}
		});
	}

	// The responses to connections that are closed already: each one is compared with all connections
	for (int i = 0; i < lateWorkerCount; ++i){
		workers.emplace_back([&server, &isStopping](){
			const imthttp::IResponseDispatcher* dispatcherPtr = &server.server;
			imthttp::ConstResponsePtr responsePtr(
						new imthttp::CHttpResponse(
									imthttp::IProtocolEngine::SC_OK,
									QByteArrayLiteral("late"),
									QByteArrayLiteral("text/plain"),
									*server.engine));

			while (!isStopping){
				dispatcherPtr->SendResponse(QByteArrayLiteral("closed connection"), responsePtr);
			}
		});
	}

	std::vector<std::thread> clients;
	for (int i = 0; i < clientCount; ++i){
		clients.emplace_back([&server, &isStopping, &servedClientCount, &responseCount, &failureCount, i](){
			const QByteArray path = QByteArrayLiteral("/client") + QByteArray::number(i) + QByteArrayLiteral("/end");

			QTcpSocket socket;
			socket.connectToHost(QHostAddress::LocalHost, static_cast<quint16>(server.port));
			if (!socket.waitForConnected(timeout)){
				++failureCount;

				return;
			}

			bool isServed = false;
			while (!isStopping){
				socket.write(QByteArrayLiteral("GET ") + path + QByteArrayLiteral(" HTTP/1.1\r\nHost: localhost\r\n\r\n"));

				// The body of the response is the path of the request: a client gets the response to its own request only
				QByteArray received;
				while (!received.endsWith(path)){
					if (!socket.waitForReadyRead(timeout)){
						++failureCount;

						return;
					}

					received += socket.readAll();
				}

				++responseCount;

				if (!isServed){
					isServed = true;
					++servedClientCount;
				}
			}
		});
	}

	// The connections are accepted in this thread. On a slow machine it takes seconds, and a client whose connection is not accepted
	// before this thread waits for the others gets no response, so the events are handled until every client is served.
	const bool areClientsServed = QTest::qWaitFor(
				[&servedClientCount, &failureCount](){
					return servedClientCount + failureCount >= clientCount;
				},
				timeout);

	QTest::qWait(duration);
	isStopping = true;

	// The workers may stop before the last requests are answered
	std::atomic<bool> areClientsFinished(false);
	std::thread lastWorker([&server, &areClientsFinished](){
		while (!areClientsFinished){
			server.RespondToHeld();
			std::this_thread::yield();
		}
	});

	for (std::thread& client : clients){
		client.join();
	}

	areClientsFinished = true;
	lastWorker.join();

	for (std::thread& worker : workers){
		worker.join();
	}

	QVERIFY(areClientsServed);
	QCOMPARE(failureCount.load(), 0);
	QVERIFY(responseCount.load() > clientCount);
}


void CTcpServerConnectionTest::QueuedConnectionsAreServedTest()
{
	CThreadWarningCatcher warnings;

	SServer server(1, false, true, false, 1);
	QVERIFY(server.IsListening());

	CClient client1;
	CClient client2;
	CClient client3;
	QVERIFY(client1.Connect(server.port));
	client1.SendGet("/c1");
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetHeld().size(), 1, 5000);

	QVERIFY(client2.Connect(server.port));
	client2.SendGet("/c2");
	QVERIFY(client3.Connect(server.port));
	client3.SendGet("/c3");

	// The limit is reached: the queued connections are not served
	QTest::qWait(300);
	QCOMPARE(server.servlet->GetHeld().size(), 1);
	QCOMPARE(server.servlet->GetHeld().first().path, QByteArray("/c1"));

	QCOMPARE(server.RespondToHeld(), 1);
	QTRY_COMPARE_WITH_TIMEOUT(client1.GetResponseCount(), 1, 5000);
	client1.Disconnect();

	// The connection of the first client is closed: the second one is served
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetHeld().size(), 1, 5000);
	QCOMPARE(server.servlet->GetHeld().first().path, QByteArray("/c2"));

	QCOMPARE(server.RespondToHeld(), 1);
	QTRY_COMPARE_WITH_TIMEOUT(client2.GetResponseCount(), 1, 5000);
	client2.Disconnect();

	// The second connection was a queued one: after it the third one is served
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetHeld().size(), 1, 5000);
	QCOMPARE(server.servlet->GetHeld().first().path, QByteArray("/c3"));

	QCOMPARE(server.RespondToHeld(), 1);
	QTRY_COMPARE_WITH_TIMEOUT(client3.GetResponseCount(), 1, 5000);
	client3.Disconnect();

	QTest::qWait(200);

	const QStringList messages = warnings.GetMessages();
	QVERIFY2(messages.isEmpty(), qPrintable(messages.join(QStringLiteral("; "))));
}


// A new HTTP port of the connection interface moves the running server: the old port is closed, a request on the new one is handled
// once (the server object is the same, its connection to the handler is not doubled)
void CTcpServerConnectionTest::PortChangeMovesServerTest()
{
	SServer server(2);
	QVERIFY(server.IsListening());
	const int firstPort = server.port;

	const int secondPort = FindFreePort();
	QVERIFY(secondPort != 0 && secondPort != firstPort);
	server.connection->SetPort(imtcom::IServerConnectionInterface::PT_HTTP, secondPort);

	const imtcom::IServer* serverPtr = &server.server;
	QCOMPARE(serverPtr->GetServerStatus(), imtcom::IServer::SS_LISTENING);

	CClient oldClient;
	QVERIFY(!oldClient.Connect(firstPort));

	CClient client;
	QVERIFY(client.Connect(secondPort));
	client.SendGet("/moved");
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetHeld().size(), 1, 5000);
	QTest::qWait(300);
	QCOMPARE(server.servlet->GetHeld().size(), 1);

	QCOMPARE(server.RespondToHeld(), 1);
	QTRY_COMPARE_WITH_TIMEOUT(client.GetResponseCount(), 1, 5000);
	client.Disconnect();
}


// The settings are loaded again (a file of the settings changed): the loaded port moves the server as a set one does
void CTcpServerConnectionTest::LoadedPortMovesServerTest()
{
	SServer server(2);
	QVERIFY(server.IsListening());

	const int newPort = FindFreePort();
	QVERIFY(newPort != 0 && newPort != server.port);
	imtcom::CServerConnectionInterfaceParam loaded;
	loaded.RegisterProtocol(imtcom::IServerConnectionInterface::PT_HTTP);
	loaded.SetPort(imtcom::IServerConnectionInterface::PT_HTTP, newPort);

	iser::CMemoryWriteArchive writeArchive;
	QVERIFY(loaded.Serialize(writeArchive));
	iser::CMemoryReadArchive readArchive(writeArchive);
	QVERIFY(server.connection->Serialize(readArchive));

	CClient client;
	QVERIFY(client.Connect(newPort));
	client.SendGet("/loaded");
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetHeld().size(), 1, 5000);
	QCOMPARE(server.RespondToHeld(), 1);
	QTRY_COMPARE_WITH_TIMEOUT(client.GetResponseCount(), 1, 5000);
	client.Disconnect();
}


// A port that another program listens on cannot be taken: the server stays on its port and goes on working
void CTcpServerConnectionTest::BusyPortKeepsServerTest()
{
	SServer server(2);
	QVERIFY(server.IsListening());

	QTcpServer otherProgram;
	QVERIFY(otherProgram.listen(QHostAddress::Any, 0));

	QTest::ignoreMessage(QtDebugMsg, QRegularExpression(QStringLiteral("Tcp server could not be started on port")));
	server.connection->SetPort(imtcom::IServerConnectionInterface::PT_HTTP, otherProgram.serverPort());

	CClient client;
	QVERIFY(client.Connect(server.port));
	client.SendGet("/stays");
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetHeld().size(), 1, 5000);

	QCOMPARE(server.RespondToHeld(), 1);
	QTRY_COMPARE_WITH_TIMEOUT(client.GetResponseCount(), 1, 5000);
	client.Disconnect();
}


// The server stopped by StopServer stays stopped when the port changes
void CTcpServerConnectionTest::StoppedServerStaysStoppedTest()
{
	SServer server(2);
	imtcom::IServer* serverPtr = &server.server;
	QVERIFY(serverPtr->StopServer());

	const int newPort = FindFreePort();
	QVERIFY(newPort != 0 && newPort != server.port);
	server.connection->SetPort(imtcom::IServerConnectionInterface::PT_HTTP, newPort);
	QCoreApplication::processEvents();

	QCOMPARE(serverPtr->GetServerStatus(), imtcom::IServer::SS_NOT_STARTED);
	CClient client;
	QVERIFY(!client.Connect(newPort));
}


// The server that is not started on creation but by StartServer takes a new port as well
void CTcpServerConnectionTest::StartedServerMovesTest()
{
	SServer server(2, false, false);
	imtcom::IServer* serverPtr = &server.server;
	QCOMPARE(serverPtr->GetServerStatus(), imtcom::IServer::SS_NOT_STARTED);
	QVERIFY(serverPtr->StartServer());
	QVERIFY(server.IsListening());

	const int newPort = FindFreePort();
	QVERIFY(newPort != 0 && newPort != server.port);
	server.connection->SetPort(imtcom::IServerConnectionInterface::PT_HTTP, newPort);

	CClient oldClient;
	QVERIFY(!oldClient.Connect(server.port));

	CClient client;
	QVERIFY(client.Connect(newPort));
	client.SendGet("/started");
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetHeld().size(), 1, 5000);
	QCOMPARE(server.RespondToHeld(), 1);
	QTRY_COMPARE_WITH_TIMEOUT(client.GetResponseCount(), 1, 5000);
	client.Disconnect();
}


// Only a changed port moves the server. The port of the system (0) would be another one on each notification; a port that could not
// be listened on is not tried again when another part of the settings changes (or the same settings are loaded again)
void CTcpServerConnectionTest::OnlyChangedPortMovesServerTest()
{
	SServer server(2);
	QVERIFY(server.IsListening());
	const int firstPort = server.port;

	server.connection->SetPort(imtcom::IServerConnectionInterface::PT_HTTP, 0);
	CClient firstClient;
	QVERIFY(firstClient.Connect(firstPort));
	firstClient.Disconnect();

	QTcpServer otherProgram;
	QVERIFY(otherProgram.listen(QHostAddress::Any, 0));
	const int busyPort = otherProgram.serverPort();
	QTest::ignoreMessage(QtDebugMsg, QRegularExpression(QStringLiteral("Tcp server could not be started on port")));
	server.connection->SetPort(imtcom::IServerConnectionInterface::PT_HTTP, busyPort);

	// The port is free now, but it is not set again
	otherProgram.close();
	server.connection->SetHost(QStringLiteral("other"));

	CClient client;
	QVERIFY(client.Connect(firstPort));
	client.SendGet("/stays");
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetHeld().size(), 1, 5000);
	QCOMPARE(server.RespondToHeld(), 1);
	QTRY_COMPARE_WITH_TIMEOUT(client.GetResponseCount(), 1, 5000);
	client.Disconnect();
}


// The server that is asked to be secure and cannot be does not listen when it moves to another port: also not on the previous port
// without the encryption. The SSL settings that are not a model tell nothing about their change before
void CTcpServerConnectionTest::RefusedEncryptionStopsMovedServerTest()
{
	SServer server(2, false, true, true);
	QVERIFY(server.IsListening());

	server.SetSecure(true, false);

	const int newPort = FindFreePort();
	QVERIFY(newPort != 0 && newPort != server.port);
	server.connection->SetPort(imtcom::IServerConnectionInterface::PT_HTTP, newPort);

	const imtcom::IServer* serverPtr = &server.server;
	QCOMPARE(serverPtr->GetServerStatus(), imtcom::IServer::SS_NOT_STARTED);

	CClient oldPortClient;
	QVERIFY(!oldPortClient.Connect(server.port));

	CClient newPortClient;
	QVERIFY(!newPortClient.Connect(newPort));
}


// The server stopped by StopServer stays stopped when the SSL settings change. The server started by StartServer follows them
void CTcpServerConnectionTest::StoppedServerStaysStoppedOnSslChangeTest()
{
	SServer server(2, false, true, true);
	imtcom::IServer* serverPtr = &server.server;
	QVERIFY(serverPtr->StopServer());

	server.SetSecure(false);
	QCoreApplication::processEvents();
	QCOMPARE(serverPtr->GetServerStatus(), imtcom::IServer::SS_NOT_STARTED);

	SServer startedServer(2, false, false, true);
	imtcom::IServer* startedServerPtr = &startedServer.server;
	QVERIFY(startedServerPtr->StartServer());

	startedServer.SetSecure(true);
	QTRY_COMPARE_WITH_TIMEOUT(startedServerPtr->GetServerStatus(), imtcom::IServer::SS_NOT_STARTED, 5000);
}


// The SSL settings changed in another thread (a request of a client) restart the server in its own thread: the server and its sockets
// are not touched from the other thread
void CTcpServerConnectionTest::SslChangeInAnotherThreadIsQueuedTest()
{
	SServer server(2, false, true, true);
	QVERIFY(server.IsListening());
	server.sslManager->isFailing = false;

	CThreadWarningCatcher catcher;

	std::thread changer([&server](){ server.SetSecure(true); });
	changer.join();

	// The restart is queued to the thread of the server
	QCoreApplication::processEvents();
	QVERIFY(server.IsListening());

	// The server expects the encryption now: a request without it is not served
	CClient client;
	QVERIFY(client.Connect(server.port));
	client.SendGet("/plain");
	QTest::qWait(300);
	QCOMPARE(server.servlet->GetHeld().size(), 0);

	QVERIFY2(catcher.GetMessages().isEmpty(), qPrintable(catcher.GetMessages().join(QLatin1Char('\n'))));
}


// 200 connections are open at the same time on 2 threads, each of them gets its own response, in any order, and can be used again
void CTcpServerConnectionTest::ManyConnectionsAreServedByFewThreadsTest()
{
	SServer server(2);
	QVERIFY(server.IsListening());

	const int clientCount = 200;
	std::vector<std::unique_ptr<QTcpSocket>> clients;
	for (int index = 0; index < clientCount; ++index){
		clients.push_back(std::make_unique<QTcpSocket>());
		clients.back()->connectToHost(QHostAddress::LocalHost, quint16(server.port));
	}

	for (int round = 1; round <= 2; ++round){
		for (int index = 0; index < clientCount; ++index){
			QTRY_COMPARE_WITH_TIMEOUT(clients[index]->state(), QAbstractSocket::ConnectedState, 10000);
			clients[index]->write(QStringLiteral("GET /round%1-client%2-end HTTP/1.1\r\nHost: localhost\r\n\r\n").arg(round).arg(index).toUtf8());
		}

		// All of them are handled at the same time: nobody waits for a thread
		QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetHeld().size(), clientCount, 20000);
		QCOMPARE(server.GetRunningThreadCount(), 2);

		QCOMPARE(server.RespondToHeld(), clientCount);
		for (int index = 0; index < clientCount; ++index){
			QByteArray received;
			const QByteArray expected = QStringLiteral("/round%1-client%2-end").arg(round).arg(index).toUtf8();
			QTRY_VERIFY_WITH_TIMEOUT((received += clients[index]->readAll()).endsWith(expected), 10000);
			QCOMPARE(received.count("HTTP/1.1 200"), 1);
		}
	}
}


// The threads of the connections use the references and the attributes of the server: they are stopped when the component is
// destroyed, while it still has them. Later, in the destructor of the server, the wrapper of the component has removed them already
void CTcpServerConnectionTest::ConnectionsStopWhenComponentIsDestroyedTest()
{
	SServer server(5);
	QVERIFY(server.IsListening());

	CClient client;
	QVERIFY(client.Connect(server.port));
	client.SendGet("/held");
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetHeld().size(), 1, 5000);
	QVERIFY(server.GetRunningThreadCount() > 0);

	// As the destructor of the wrapper does it: the component is destroyed and loses its context
	server.server.SetComponentContext(icomp::IComponentContextSharedPtr(), nullptr, false);

	QCOMPARE(server.GetRunningThreadCount(), 0);
	QVERIFY(!server.IsListening());
}


I_ADD_TEST(CTcpServerConnectionTest);


