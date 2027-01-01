// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CBeastServerHttpTest.h"
#include "BeastTestCertificate.h"
#include "BeastTestServer.h"
#include "EndlessTestClient.h"
#include "TlsTestClient.h"
#include "WebSocketTestClient.h"


// STL includes
#include <atomic>
#include <memory>
#include <stdexcept>
#include <thread>
#include <vector>

// Qt includes
#include <QtCore/QTimer>
#include <QtCore/QPointer>
#include <QtNetwork/QSslCertificate>
#include <QtNetwork/QSslKey>
#include <QtNetwork/QSslSocket>

// ACF includes
#include <istd/CChangeGroup.h>
#include <istd/CChangeNotifier.h>

// ImtCore includes
#include <imthttp/CHttpStreamingResponse.h>
#include <imthttp/CWorkerManagerComp.h>
#include <imthttp/IHttpRequestBodySink.h>
#include <imthttp/IResponseBodySource.h>
#include <imthttp/Test/SslTestComponents.h>


namespace
{


constexpr int s_timeoutMs = 10000;


/** Wait for data with the event loop: the servlets are called in this thread. */
bool WaitForData(QTcpSocket& socket, int timeoutMs)
{
	return QTest::qWaitFor([&socket](){ return (socket.bytesAvailable() > 0) || (socket.state() != QAbstractSocket::ConnectedState); }, timeoutMs)
				&& (socket.bytesAvailable() > 0);
}


/** Read until the text comes or the server closes the connection. */
QByteArray ReadUntil(QTcpSocket& socket, const QByteArray& text, int timeoutMs = s_timeoutMs)
{
	QByteArray retVal = socket.readAll();
	while (!retVal.contains(text) && WaitForData(socket, timeoutMs)){
		retVal += socket.readAll();
	}

	return retVal;
}


/** Read until the server closes the connection. */
QByteArray ReadAll(QTcpSocket& socket, int timeoutMs = s_timeoutMs)
{
	QByteArray retVal = socket.readAll();
	while (WaitForData(socket, timeoutMs)){
		retVal += socket.readAll();
	}

	return (socket.state() != QAbstractSocket::ConnectedState) ? retVal + socket.readAll() : QByteArray("the connection is open: ") + retVal;
}


bool Connect(QTcpSocket& socket, int port)
{
	socket.connectToHost(QHostAddress::LocalHost, quint16(port));

	return socket.waitForConnected(s_timeoutMs);
}


/** Send the request and read until the server closes the connection, not faster than given. It waits in its calls. */
QByteArray ReadSlowly(int port, const QByteArray& requestData, int bytesPerSecond)
{
	QTcpSocket socket;
	socket.setReadBufferSize(4096);
	socket.connectToHost(QHostAddress::LocalHost, quint16(port));
	if (!socket.waitForConnected(s_timeoutMs)){
		return {};
	}
	socket.write(requestData);

	QByteArray retVal;
	QElapsedTimer timer;
	timer.start();
	while ((socket.bytesAvailable() > 0) || socket.waitForReadyRead(s_timeoutMs)){
		retVal += socket.readAll();
		const qint64 pause = qint64(retVal.size()) * 1000 / bytesPerSecond - timer.elapsed();
		if (pause > 0){
			QThread::msleep(ulong(pause));
		}
	}

	return retVal;
}


/** Gives the parts one by one, each only after it was announced from another thread. */
class CDelayedBodySource: virtual public imthttp::IResponseBodySource
{
public:
	explicit CDelayedBodySource(const QByteArrayList& parts, ReadResult lastResult)
		:m_parts(parts),
		m_lastResult(lastResult)
	{
	}

	~CDelayedBodySource()
	{
		if (m_thread.joinable()){
			m_thread.join();
		}
	}

	ReadResult Read(QByteArray& data, qint64 /*maxSize*/) override
	{
		if (m_parts.isEmpty()){
			return m_lastResult;
		}

		if (!m_isAvailable.exchange(false)){
			if (m_thread.joinable()){
				m_thread.join();
			}
			m_thread = std::thread([this](){
				QThread::msleep(5);
				m_isAvailable = true;
				m_handler();
			});

			return RR_WAIT;
		}

		data = m_parts.takeFirst();

		return RR_DATA;
	}

	void SetDataAvailableHandler(const DataAvailableHandler& handler) override
	{
		m_handler = handler;
	}

	void Abort() override
	{
	}

private:
	QByteArrayList m_parts;
	const ReadResult m_lastResult;
	DataAvailableHandler m_handler;
	std::atomic<bool> m_isAvailable{false};
	std::thread m_thread;
};


CHttpTestServletComp::Handler CreateStreamingHandler(const QByteArrayList& parts, qint64 size, imthttp::IResponseBodySource::ReadResult lastResult = imthttp::IResponseBodySource::RR_END)
{
	return [parts, size, lastResult](const imthttp::CHttpRequest& request){
		return imthttp::ConstResponsePtr(new imthttp::CHttpStreamingResponse(
					imthttp::IProtocolEngine::SC_OK, "text/plain", request.GetProtocolEngine(), size,
					[parts, lastResult](){ return imthttp::IResponseBodySourcePtr(new CDelayedBodySource(parts, lastResult)); }));
	};
}


/** Makes the configuration with the certificate of the tests. */
class CBeastSslManagerComp:
			public icomp::CComponentBase,
			virtual public imtcom::ISslConfigurationManager
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CBeastSslManagerComp);
		I_REGISTER_INTERFACE(imtcom::ISslConfigurationManager);
	I_END_COMPONENT;

	// reimplemented (imtcom::ISslConfigurationManager)
	bool CreateSslConfiguration(const iprm::IParamsSet& /*params*/, QSslConfiguration& output) const override
	{
		output = QSslConfiguration();
		if (hasCertificate){
			output.setLocalCertificateChain({QSslCertificate(BeastTestCertificate::s_certificatePem, QSsl::Pem)});
			output.setPrivateKey(QSslKey(BeastTestCertificate::s_privateKeyPem, QSsl::Ec, QSsl::Pem, QSsl::PrivateKey));
		}
		if (areClientsChecked){
			output.setPeerVerifyMode(QSslSocket::VerifyPeer);
			output.setCaCertificates({QSslCertificate(BeastTestCertificate::s_certificatePem, QSsl::Pem)});
		}

		return true;
	}

	bool hasCertificate = true;
	bool areClientsChecked = false;
};


/** The settings of the encryption, switched on. */
struct TestEncryption
{
	TestEncryption()
	{
		sslParams->InitComponent();
		sslParams->enableParam.SetEnabled(true);
		sslManager->InitComponent();
	}

	BeastTestServer::Setup GetSetup() const
	{
		return [this](BeastTestServer& self){
			self.GetServer().SetRef("SslConfiguration", sslParams);
			self.GetServer().SetRef("SslConfigurationManager", sslManager);
		};
	}

	icomp::TSimSharedComponentPtr<CTestSslParamsComp> sslParams;
	icomp::TSimSharedComponentPtr<CBeastSslManagerComp> sslManager;
};


/** Connect with TLS if it is asked for. */
std::unique_ptr<QTcpSocket> CreateConnection(int port, bool isSecure)
{
	if (!isSecure){
		auto retVal = std::make_unique<QTcpSocket>();

		return Connect(*retVal, port) ? std::move(retVal) : nullptr;
	}

	auto retVal = std::make_unique<QSslSocket>();
	retVal->setPeerVerifyMode(QSslSocket::VerifyNone);
	retVal->connectToHostEncrypted(QStringLiteral("127.0.0.1"), quint16(port));

	return retVal->waitForEncrypted(s_timeoutMs) ? std::move(retVal) : nullptr;
}


bool IsPortClosed(int port)
{
	QTcpSocket socket;
	socket.connectToHost(QHostAddress::LocalHost, quint16(port));

	return !socket.waitForConnected(3000);
}


/** Let the server read its settings again, their values are the same. */
void NotifySettings(BeastTestServer& server)
{
	istd::CChangeNotifier notifier(&server.connection.GetImpl());
}


struct BodyState
{
	std::atomic<bool> wrongThread{false};
	std::atomic<bool> finished{false};
	std::atomic<bool> aborted{false};
	std::atomic<int> writes{0};
};


class CThreadBoundSink: public imthttp::IHttpRequestBodySink
{
public:
	explicit CThreadBoundSink(BodyState& state)
		:m_state(state)
	{
	}

	bool Write(const char*, qint64) override
	{
		CheckThread();
		++m_state.writes;

		return true;
	}

	bool Finish() override
	{
		CheckThread();
		m_state.finished = true;

		return true;
	}

	void Abort() override
	{
		CheckThread();
		m_state.aborted = true;
	}

private:
	void CheckThread()
	{
		if (QThread::currentThread() != m_thread){
			m_state.wrongThread = true;
		}
	}

	QThread* const m_thread = QThread::currentThread();
	BodyState& m_state;
};


class CStreamingPolicy: public icomp::CComponentBase, virtual public imthttp::IHttpRequestBodyPolicy
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CStreamingPolicy);
		I_REGISTER_INTERFACE(imthttp::IHttpRequestBodyPolicy);
	I_END_COMPONENT;

	BodyDecision DecideBody(const imthttp::CHttpRequest&) const override
	{
		BodyDecision decision;
		decision.mode = BM_STREAM;
		decision.sinkPtr = std::make_shared<CThreadBoundSink>(state);

		return decision;
	}

	mutable BodyState state;
};


// A timer needs the event loop of the thread that created it.
class CTimerSource: public imthttp::IResponseBodySource
{
public:
	explicit CTimerSource(BodyState& state)
		:m_state(state)
	{
	}

	~CTimerSource() override
	{
		CheckThread();
		m_state.finished = true;
	}

	void SetDataAvailableHandler(const DataAvailableHandler& handler) override
	{
		CheckThread();
		m_handler = handler;
	}

	ReadResult Read(QByteArray& data, qint64) override
	{
		CheckThread();
		if (!m_ready){
			QTimer::singleShot(10, &m_context, [this](){
				m_ready = true;
				m_handler();
			});

			return RR_WAIT;
		}

		data = "ok";

		return RR_DATA;
	}

	void Abort() override
	{
		CheckThread();
		m_state.aborted = true;
	}

private:
	void CheckThread()
	{
		if (QThread::currentThread() != m_context.thread()){
			m_state.wrongThread = true;
		}
	}

	QObject m_context;
	BodyState& m_state;
	DataAvailableHandler m_handler;
	bool m_ready = false;
};


/** Never has data. */
class CSilentBodySource: virtual public imthttp::IResponseBodySource
{
public:
	explicit CSilentBodySource(std::atomic<bool>& isAborted)
		:m_isAborted(isAborted)
	{
	}

	ReadResult Read(QByteArray& /*data*/, qint64 /*maxSize*/) override
	{
		return RR_WAIT;
	}

	void SetDataAvailableHandler(const DataAvailableHandler& /*handler*/) override
	{
	}

	void Abort() override
	{
		m_isAborted = true;
	}

private:
	std::atomic<bool>& m_isAborted;
};


/** Throws when it is read. */
class CFailingBodySource: virtual public imthttp::IResponseBodySource
{
public:
	ReadResult Read(QByteArray& /*data*/, qint64 /*maxSize*/) override
	{
		throw std::runtime_error("test");
	}

	void SetDataAvailableHandler(const DataAvailableHandler& /*handler*/) override
	{
	}

	void Abort() override
	{
	}
};


/** Cannot make the first servlet. */
class CFailingServletFactory: public istd::TIFactory<icomp::IComponent>
{
public:
	// reimplemented (istd::TIFactory)
	istd::TUniqueInterfacePtr<icomp::IComponent> CreateInstance(const QByteArray& /*keyId*/) const override
	{
		if (++callCount == 1){
			throw std::runtime_error("test");
		}

		auto* componentPtr = new icomp::TSimComponentWrap<CHttpTestServletComp>;
		componentPtr->InitComponent();

		return istd::TUniqueInterfacePtr<icomp::IComponent>(componentPtr);
	}

	// reimplemented (istd::IFactoryInfo)
	KeyList GetFactoryKeys() const override
	{
		return {};
	}

	mutable std::atomic<int> callCount{0};
};


} // namespace


// The requests sent together are answered in their order, the connection stays open until the client asks to close it
void CBeastServerHttpTest::RequestsOfOneConnectionTest()
{
	BeastTestServer server;
	QTcpSocket socket;
	QVERIFY(Connect(socket, server.port));

	socket.write("POST /first HTTP/1.1\r\nHost: a\r\nContent-Length: 4\r\n\r\nbody"
				"GET /second?a=b HTTP/1.1\r\nHost: a\r\n\r\n"
				"HEAD /third HTTP/1.1\r\nHost: a\r\n\r\n");
	QByteArray answers = ReadUntil(socket, "/second|");
	QVERIFY2(answers.contains("/first|body"), answers.constData());
	QVERIFY(answers.indexOf("/first|") < answers.indexOf("/second|"));

	socket.write("GET /last HTTP/1.1\r\nHost: a\r\nConnection: close\r\n\r\n");
	answers += ReadAll(socket);
	QCOMPARE(answers.count("HTTP/1.1 200"), 4);
	QVERIFY(!answers.contains("/third|"));
	QVERIFY2(answers.endsWith("/last|"), answers.constData());
}


void CBeastServerHttpTest::ChunkedRequestTest()
{
	BeastTestServer server;
	QTcpSocket socket;
	QVERIFY(Connect(socket, server.port));

	socket.write("POST /chunks HTTP/1.1\r\nHost: a\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nabc\r\n");
	QVERIFY(socket.waitForBytesWritten(s_timeoutMs));
	QTest::qWait(50);
	socket.write("2\r\nde\r\n0\r\n\r\n");
	const QByteArray answer = ReadUntil(socket, "/chunks|abcde");
	QVERIFY2(answer.endsWith("/chunks|abcde"), answer.constData());
}


void CBeastServerHttpTest::InvalidRequestTest_data()
{
	QTest::addColumn<QByteArray>("data");

	QTest::newRow("no request") << QByteArray("something else\r\n\r\n");
	QTest::newRow("two lengths of the body") << QByteArray("POST / HTTP/1.1\r\nHost: a\r\nContent-Length: 3\r\nTransfer-Encoding: chunked\r\n\r\n");
	QTest::newRow("too big head") << QByteArray("GET / HTTP/1.1\r\nHost: a\r\nX: " + QByteArray(100000, 'x') + "\r\n\r\n");
	QTest::newRow("wrong chunk") << QByteArray("POST / HTTP/1.1\r\nHost: a\r\nTransfer-Encoding: chunked\r\n\r\nzz\r\n");
}


void CBeastServerHttpTest::InvalidRequestTest()
{
	QFETCH(QByteArray, data);

	BeastTestServer server;
	QTcpSocket socket;
	QVERIFY(Connect(socket, server.port));
	socket.write(data);
	const QByteArray answer = ReadAll(socket);
	QVERIFY2(answer.startsWith("HTTP/1.1 400"), answer.constData());

	QTcpSocket next;
	QVERIFY(Connect(next, server.port));
	next.write("GET /next HTTP/1.1\r\nHost: a\r\n\r\n");
	QVERIFY(ReadUntil(next, "/next|").contains("/next|"));
}


void CBeastServerHttpTest::TooBigBodyIsRefusedBeforeItIsSentTest()
{
	BeastTestServer server([](BeastTestServer& self){ self.httpEngine->SetIntAttr("MaxBodySize", 1000); });
	QTcpSocket socket;
	QVERIFY(Connect(socket, server.port));
	socket.write("POST / HTTP/1.1\r\nHost: a\r\nContent-Length: 1001\r\nExpect: 100-continue\r\n\r\n");
	const QByteArray answer = ReadAll(socket);
	QVERIFY2(answer.startsWith("HTTP/1.1 413"), answer.constData());
	QVERIFY(!answer.contains("100 Continue"));
}


// The server reads for a while what the client still sends, but not for ever
void CBeastServerHttpTest::EndlessBodyAfterRefusalTest()
{
	BeastTestServer server([](BeastTestServer& self){ self.httpEngine->SetIntAttr("MaxBodySize", 1000); });

	// The time can run out while a read is already done, so one client could be lucky
	const int clientsCount = 8;
	std::vector<std::thread> clients;
	std::atomic<int> closedCount = 0;
	std::atomic<int> endedCount = 0;
	for (int i = 0; i < clientsCount; ++i){
		clients.emplace_back([&](){
			const int closedMs = EndlessTestClient::SendUntilClosed(
						server.port, "POST / HTTP/1.1\r\nHost: a\r\nContent-Length: 1000000000000\r\n\r\n", s_timeoutMs);
			if (closedMs >= 0){
				++closedCount;
			}
			++endedCount;
		});
	}
	const auto clientsGuard = qScopeGuard([&clients](){
		for (std::thread& client: clients){
			client.join();
		}
	});

	QTRY_COMPARE_WITH_TIMEOUT(endedCount.load(), clientsCount, 3 * s_timeoutMs);
	QCOMPARE(closedCount.load(), clientsCount);
	QTRY_COMPARE_WITH_TIMEOUT(server.GetServer().GetConnectionCount(), 0, s_timeoutMs);
}


void CBeastServerHttpTest::ContinueTest()
{
	BeastTestServer server;
	QTcpSocket socket;
	QVERIFY(Connect(socket, server.port));
	socket.write("POST /body HTTP/1.1\r\nHost: a\r\nContent-Length: 4\r\nExpect: 100-continue\r\n\r\n");
	QVERIFY(ReadUntil(socket, "\r\n\r\n").startsWith("HTTP/1.1 100"));
	socket.write("text");
	QVERIFY(ReadUntil(socket, "/body|text").endsWith("/body|text"));
}


void CBeastServerHttpTest::UnfinishedHeadTest()
{
	BeastTestServer server([](BeastTestServer& self){ self.GetServer().SetIntAttr("KeepAliveTimeoutMs", 500); });
	QTcpSocket socket;
	QVERIFY(Connect(socket, server.port));

	// A client that sends a little all the time does not hold the connection either
	QElapsedTimer timer;
	timer.start();
	socket.write("GET / HTTP/1.1\r\nX: ");
	while ((socket.state() == QAbstractSocket::ConnectedState) && (timer.elapsed() < s_timeoutMs)){
		socket.write("x");
		QTest::qWait(50);
	}
	QVERIFY2(timer.elapsed() < 5000, qPrintable(QString::number(timer.elapsed())));
	QTRY_COMPARE_WITH_TIMEOUT(server.GetServer().GetConnectionCount(), 0, s_timeoutMs);
}


void CBeastServerHttpTest::SlowClientTest_data()
{
	QTest::addColumn<bool>("isSecure");
	QTest::addColumn<QByteArray>("connectionHeader");

	QTest::newRow("kept connection") << false << QByteArray();
	QTest::newRow("closed connection") << false << QByteArrayLiteral("Connection: close\r\n");
	QTest::newRow("kept connection, TLS") << true << QByteArray();
	QTest::newRow("closed connection, TLS") << true << QByteArrayLiteral("Connection: close\r\n");
}


// The system takes a big response at once and the client reads it for longer than the server waits for the next request
void CBeastServerHttpTest::SlowClientTest()
{
	QFETCH(bool, isSecure);
	QFETCH(QByteArray, connectionHeader);

	TestEncryption encryption;
	const auto encryptionSetup = isSecure ? encryption.GetSetup() : BeastTestServer::Setup();
	BeastTestServer server([encryptionSetup](BeastTestServer& self){
		if (encryptionSetup){
			encryptionSetup(self);
		}
		self.GetServer().SetIntAttr("KeepAliveTimeoutMs", 500);
	});

	// 7 s: also longer than the server waits for the client at the end of a connection
	const int bodySize = 3500000;
	const int bytesPerSecond = bodySize / 7;
	const QByteArray requestData = "GET /taken HTTP/1.1\r\nHost: a\r\n" + connectionHeader + "\r\n";
	QByteArray answer;
	std::atomic<bool> isFinished = false;
	std::thread client([&](){
		// The clients of Qt read ahead or lose the rest of a closed connection
		answer = isSecure
					? TlsTestClient(false, true).Exchange(server.port, requestData, bytesPerSecond)
					: ReadSlowly(server.port, requestData, bytesPerSecond);
		isFinished = true;
	});
	const auto clientGuard = qScopeGuard([&client](){ client.join(); });

	QTRY_COMPARE_WITH_TIMEOUT(server.httpServlet->GetTakenRequests().size(), 1, s_timeoutMs);
	const imthttp::IRequest& request = *server.httpServlet->GetTakenRequests().first();
	imthttp::ConstResponsePtr responsePtr = CHttpTestServletComp::CreateResponse(request, QByteArray(bodySize, 'b'));
	QVERIFY(server.GetServer().SendResponse(request.GetRequestId(), responsePtr));

	QTRY_VERIFY_WITH_TIMEOUT(isFinished, 30000);
	QVERIFY2(answer.size() > bodySize, qPrintable(QStringLiteral("Only %1 bytes have come").arg(answer.size())));
	QTRY_COMPARE_WITH_TIMEOUT(server.GetServer().GetConnectionCount(), 0, s_timeoutMs);
}


void CBeastServerHttpTest::AnswerOfAnotherThreadTest()
{
	BeastTestServer server;
	QTcpSocket socket;
	QVERIFY(Connect(socket, server.port));
	socket.write("GET /taken HTTP/1.1\r\nHost: a\r\n\r\n");
	QTRY_COMPARE_WITH_TIMEOUT(server.httpServlet->GetTakenRequests().size(), 1, s_timeoutMs);

	const imthttp::IRequest& request = *server.httpServlet->GetTakenRequests().first();
	bool isFirstSent = false;
	bool isSecondSent = true;
	std::thread worker([&](){
		imthttp::ConstResponsePtr responsePtr = CHttpTestServletComp::CreateResponse(request, "late");
		isFirstSent = server.GetServer().SendResponse(request.GetRequestId(), responsePtr);
		isSecondSent = server.GetServer().SendResponse(request.GetRequestId(), responsePtr);
	});
	worker.join();
	QVERIFY(isFirstSent);
	QVERIFY(!isSecondSent);
	QVERIFY(ReadUntil(socket, "late").endsWith("late"));
}


// The components are created in the main thread, the servlets with them: a handler in another thread can block both
void CBeastServerHttpTest::HandlerIsCalledInMainThreadTest()
{
	BeastTestServer server;
	QThread* threadPtr = nullptr;
	server.httpServlet->handler = [&threadPtr](const imthttp::CHttpRequest& request){
		threadPtr = QThread::currentThread();

		return CHttpTestServletComp::CreateResponse(request, "done");
	};
	QTcpSocket socket;
	QVERIFY(Connect(socket, server.port));
	socket.write("GET / HTTP/1.1\r\nHost: a\r\n\r\n");
	QVERIFY(ReadUntil(socket, "done").endsWith("done"));
	QCOMPARE(threadPtr, QThread::currentThread());
}


// A client that comes while the application is created waits, and gets its answer afterwards
void CBeastServerHttpTest::RequestDuringCreationTest()
{
	BeastTestServer server([](BeastTestServer& self){ self.isApplicationReady = false; });
	QVERIFY(server.IsListening());

	QTcpSocket socket;
	QVERIFY(Connect(socket, server.port));
	socket.write("GET /early HTTP/1.1\r\nHost: a\r\n\r\n");
	QVERIFY(socket.waitForBytesWritten(s_timeoutMs));

	// The main thread is busy
	QThread::msleep(300);
	QCOMPARE(server.GetServer().GetConnectionCount(), 0);

	QVERIFY(ReadUntil(socket, "/early|").contains("/early|"));
}


void CBeastServerHttpTest::SlowHandlerTest()
{
	BeastTestServer server([](BeastTestServer& self){ self.GetServer().SetIntAttr("RequestProcessingTimeoutMs", 200); });
	QTcpSocket socket;
	QVERIFY(Connect(socket, server.port));
	socket.write("GET /taken HTTP/1.1\r\nHost: a\r\n\r\n");
	const QByteArray answer = ReadAll(socket);
	QVERIFY2(answer.startsWith("HTTP/1.1 503"), answer.constData());

	// The late answer reaches nobody
	const imthttp::IRequest& request = *server.httpServlet->GetTakenRequests().first();
	imthttp::ConstResponsePtr responsePtr = CHttpTestServletComp::CreateResponse(request, "late");
	QVERIFY(!server.GetServer().SendResponse(request.GetRequestId(), responsePtr));
}


void CBeastServerHttpTest::AnswerAfterWatchingTest_data()
{
	QTest::addColumn<bool>("isSecure");

	QTest::newRow("plain") << false;
	QTest::newRow("TLS") << true;
}


// The server reads from the client while it waits for the answer: this ends in time, and the next requests are not lost
void CBeastServerHttpTest::AnswerAfterWatchingTest()
{
	QFETCH(bool, isSecure);

	TestEncryption encryption;
	BeastTestServer server(isSecure ? encryption.GetSetup() : BeastTestServer::Setup());
	const std::unique_ptr<QTcpSocket> socketPtr = CreateConnection(server.port, isSecure);
	QVERIFY(socketPtr != nullptr);

	for (int round = 0; round < 2; ++round){
		// The second time the next request is sent while the first one is processed
		const bool isNextSent = (round == 1);

		socketPtr->write("GET /taken HTTP/1.1\r\nHost: a\r\n\r\n");
		QTRY_COMPARE_WITH_TIMEOUT(server.httpServlet->GetTakenRequests().size(), round + 1, s_timeoutMs);
		QTest::qWait(1300);
		if (isNextSent){
			socketPtr->write("POST /next HTTP/1.1\r\nHost: a\r\nContent-Length: 4\r\n\r\nbo");
			QTest::qWait(200);
		}

		const imthttp::IRequest& request = *server.httpServlet->GetTakenRequests().last();
		imthttp::ConstResponsePtr responsePtr = CHttpTestServletComp::CreateResponse(request, "late");
		QVERIFY(server.GetServer().SendResponse(request.GetRequestId(), responsePtr));
		const QByteArray answer = ReadUntil(*socketPtr, "late");
		QVERIFY2(answer.endsWith("late"), answer.constData());

		socketPtr->write(isNextSent ? "dy" : "POST /next HTTP/1.1\r\nHost: a\r\nContent-Length: 4\r\n\r\nbody");
		const QByteArray nextAnswer = ReadUntil(*socketPtr, "/next|body");
		QVERIFY2(nextAnswer.endsWith("/next|body"), nextAnswer.constData());
	}
}


void CBeastServerHttpTest::ClientLeavesWhileItWaitsTest_data()
{
	QTest::addColumn<bool>("isStreamed");
	QTest::addColumn<bool>("isSecure");

	QTest::addColumn<bool>("isPipelined");

	QTest::newRow("handler") << false << false << false;
	QTest::newRow("handler, TLS") << false << true << false;
	QTest::newRow("body") << true << false << false;
	QTest::newRow("body, TLS") << true << true << false;
	QTest::newRow("handler, full buffer") << false << false << true;
	QTest::newRow("body, full buffer") << true << false << true;
}


// The place of a client that has left is free, also if its answer never comes
void CBeastServerHttpTest::ClientLeavesWhileItWaitsTest()
{
	QFETCH(bool, isStreamed);
	QFETCH(bool, isSecure);

	QFETCH(bool, isPipelined);
	std::atomic<bool> isAborted{false};
	TestEncryption encryption;
	BeastTestServer server([&](BeastTestServer& self){
		if (isSecure){
			encryption.GetSetup()(self);
		}
		if (isPipelined){
			self.GetServer().SetIntAttr("RequestInactivityTimeoutMs", 500);
		}
	});
	server.httpServlet->handler = [&isAborted](const imthttp::CHttpRequest& request){
		return imthttp::ConstResponsePtr(new imthttp::CHttpStreamingResponse(
					imthttp::IProtocolEngine::SC_OK, "text/plain", request.GetProtocolEngine(), -1,
					[&isAborted](){ return imthttp::IResponseBodySourcePtr(new CSilentBodySource(isAborted)); }));
	};

	std::unique_ptr<QTcpSocket> socketPtr = CreateConnection(server.port, isSecure);
	QVERIFY(socketPtr != nullptr);
	socketPtr->write(isStreamed ? "GET /stream HTTP/1.1\r\nHost: a\r\n\r\n" : "GET /taken HTTP/1.1\r\nHost: a\r\n\r\n");
	if (isStreamed){
		QVERIFY(ReadUntil(*socketPtr, "\r\n\r\n").startsWith("HTTP/1.1 200"));
	}
	else{
		QTRY_COMPARE_WITH_TIMEOUT(server.httpServlet->GetTakenRequests().size(), 1, s_timeoutMs);
	}
	QCOMPARE(server.GetServer().GetConnectionCount(), 1);

	if (isPipelined){
		socketPtr->write("POST /next HTTP/1.1\r\nHost: a\r\nContent-Length: 80000\r\n\r\n" + QByteArray(80000, 'x'));
		QTRY_COMPARE_WITH_TIMEOUT(socketPtr->bytesToWrite(), 0, s_timeoutMs);
	}
	socketPtr->disconnectFromHost();
	QTRY_COMPARE_WITH_TIMEOUT(server.GetServer().GetConnectionCount(), 0, s_timeoutMs);
	if (isStreamed){
		QTRY_VERIFY_WITH_TIMEOUT(isAborted, s_timeoutMs);
	}
	else{
		const imthttp::IRequest& request = *server.httpServlet->GetTakenRequests().first();
		imthttp::ConstResponsePtr responsePtr = CHttpTestServletComp::CreateResponse(request, "late");
		QVERIFY(!server.GetServer().SendResponse(request.GetRequestId(), responsePtr));
	}
}


void CBeastServerHttpTest::TimeoutBeforeDispatchTest()
{
	BeastTestServer server([](BeastTestServer& self){ self.GetServer().SetIntAttr("RequestProcessingTimeoutMs", 150); });
	QTcpSocket socket;
	QVERIFY(Connect(socket, server.port));
	socket.write("POST /taken HTTP/1.1\r\nHost: a\r\nContent-Length: 1\r\n\r\nx");
	// No event processing on the component thread until the network has answered.
	QVERIFY(socket.waitForReadyRead(s_timeoutMs));
	QVERIFY(socket.readAll().startsWith("HTTP/1.1 503"));
	QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
	QVERIFY(server.httpServlet->GetTakenRequests().isEmpty());
}


void CBeastServerHttpTest::SinkThreadTest_data()
{
	QTest::addColumn<bool>("isComplete");

	QTest::newRow("finish") << true;
	QTest::newRow("abort") << false;
}


void CBeastServerHttpTest::SinkThreadTest()
{
	QFETCH(bool, isComplete);

	icomp::TSimSharedComponentPtr<CStreamingPolicy> policy;
	policy->InitComponent();
	BeastTestServer server([&policy](BeastTestServer& self){ self.httpEngine->SetRef("BodyPolicy", policy); });
	QTcpSocket socket;
	QVERIFY(Connect(socket, server.port));
	socket.write("POST /file HTTP/1.1\r\nHost: a\r\nContent-Length: 3\r\n\r\na");
	QTRY_VERIFY_WITH_TIMEOUT(policy->state.writes >= 1, s_timeoutMs);
	socket.write("b");
	QTRY_VERIFY_WITH_TIMEOUT(policy->state.writes >= 2, s_timeoutMs);
	if (isComplete){
		socket.write("c");
		QVERIFY(ReadUntil(socket, "/file|").contains("/file|"));
		QVERIFY(policy->state.finished);
		QVERIFY(!policy->state.aborted);
	}
	else{
		socket.abort();
		QTRY_VERIFY_WITH_TIMEOUT(policy->state.aborted, s_timeoutMs);
		QVERIFY(!policy->state.finished);
	}
	QVERIFY(!policy->state.wrongThread);
}


void CBeastServerHttpTest::SourceThreadTest()
{
	BodyState state;
	BeastTestServer server;
	server.httpServlet->handler = [&state](const imthttp::CHttpRequest& request){
		return imthttp::ConstResponsePtr(new imthttp::CHttpStreamingResponse(
					imthttp::IProtocolEngine::SC_OK, "text/plain", request.GetProtocolEngine(), 2,
					[&state](){ return imthttp::IResponseBodySourcePtr(new CTimerSource(state)); }));
	};

	QTcpSocket socket;
	QVERIFY(Connect(socket, server.port));
	socket.write("GET /file HTTP/1.1\r\nHost: a\r\nConnection: close\r\n\r\n");
	QVERIFY(ReadAll(socket).endsWith("ok"));
	QTRY_VERIFY_WITH_TIMEOUT(state.finished, s_timeoutMs);
	QVERIFY(!state.aborted);
	QVERIFY(!state.wrongThread);
}


void CBeastServerHttpTest::FailedHandlerTest_data()
{
	QTest::addColumn<bool>("takesOwnership");
	QTest::newRow("throw before transfer") << false;
	QTest::newRow("throw after transfer") << true;
}


void CBeastServerHttpTest::FailedHandlerTest()
{
	BeastTestServer server;
	QFETCH(bool, takesOwnership);

	QPointer<const imthttp::CHttpRequest> observed;
	bool called = false;
	server.httpServlet->handler = [&](const imthttp::CHttpRequest& request) -> imthttp::ConstResponsePtr {
		called = true;
		observed = &request;
		if (takesOwnership){
			Q_EMIT request.OwnershipTaken();
		}

		throw std::runtime_error("test");
	};
	QTcpSocket socket;
	QVERIFY(Connect(socket, server.port));
	socket.write("GET / HTTP/1.1\r\nHost: a\r\n\r\n");
	const QByteArray answer = ReadAll(socket);
	QVERIFY2(answer.startsWith("HTTP/1.1 500"), answer.constData());
	QVERIFY(called);
	QCOMPARE(!observed.isNull(), takesOwnership);
	if (takesOwnership){
		delete observed.data();
	}
}


void CBeastServerHttpTest::StreamedBodyTest_data()
{
	QTest::addColumn<bool>("isSizeKnown");
	QTest::addColumn<QByteArray>("version");

	QTest::newRow("known size") << true << QByteArray("1.1");
	QTest::newRow("chunks") << false << QByteArray("1.1");
	QTest::newRow("until the end of the connection") << false << QByteArray("1.0");
}


// The parts of the body come later from another thread
void CBeastServerHttpTest::StreamedBodyTest()
{
	QFETCH(bool, isSizeKnown);
	QFETCH(QByteArray, version);

	QByteArrayList parts;
	for (int index = 0; index < 20; ++index){
		parts.append(QByteArray(1000 + index, char('a' + index)));
	}
	const QByteArray body = parts.join();

	BeastTestServer server;
	server.httpServlet->handler = CreateStreamingHandler(parts, isSizeKnown ? body.size() : -1);

	QTcpSocket socket;
	QVERIFY(Connect(socket, server.port));
	socket.write("GET / HTTP/" + version + "\r\nHost: a\r\nConnection: close\r\n\r\n");
	const QByteArray answer = ReadAll(socket);
	const qsizetype headSize = answer.indexOf("\r\n\r\n") + 4;
	QByteArray received = answer.mid(headSize);
	if (answer.left(headSize).contains("chunked")){
		QByteArray data;
		while (!received.isEmpty()){
			const qsizetype lineEnd = received.indexOf("\r\n");
			const qsizetype size = received.left(lineEnd).toInt(nullptr, 16);
			data += received.mid(lineEnd + 2, size);
			received = received.mid(lineEnd + 2 + size + 2);
			if (size == 0){
				break;
			}
		}
		received = data;
		QVERIFY(!isSizeKnown && (version == "1.1"));
	}
	QCOMPARE(received, body);
}


void CBeastServerHttpTest::BrokenStreamTest()
{
	BeastTestServer server;
	server.httpServlet->handler = CreateStreamingHandler({"part"}, 1000, imthttp::IResponseBodySource::RR_ERROR);

	QTcpSocket socket;
	QVERIFY(Connect(socket, server.port));
	socket.write("GET / HTTP/1.1\r\nHost: a\r\n\r\n");
	const QByteArray answer = ReadAll(socket);
	QVERIFY2(answer.endsWith("part"), answer.constData());
	QTRY_COMPARE_WITH_TIMEOUT(server.GetServer().GetConnectionCount(), 0, s_timeoutMs);
}


void CBeastServerHttpTest::InvalidBlockTest_data()
{
	QTest::addColumn<int>("size");

	QTest::newRow("empty") << 0;
	QTest::newRow("larger than requested") << 300000;
}


void CBeastServerHttpTest::InvalidBlockTest()
{
	QFETCH(int, size);

	BeastTestServer server;
	server.httpServlet->handler = CreateStreamingHandler({QByteArray(size, 'x')}, -1);
	QTcpSocket socket;
	QVERIFY(Connect(socket, server.port));
	socket.write("GET /file HTTP/1.1\r\nHost: a\r\nConnection: close\r\n\r\n");
	const QByteArray answer = ReadAll(socket);
	QVERIFY(answer.startsWith("HTTP/1.1 200"));
	QVERIFY(answer.contains("chunked"));
	QCOMPARE(answer.indexOf("\r\n\r\n") + 4, answer.size());
}


void CBeastServerHttpTest::FailedBodySourceTest_data()
{
	QTest::addColumn<bool>("isCreated");

	QTest::newRow("creation") << false;
	QTest::newRow("reading") << true;
}


// An exception in a thread of a pool would end the program
void CBeastServerHttpTest::FailedBodySourceTest()
{
	QFETCH(bool, isCreated);

	BeastTestServer server;
	server.httpServlet->handler = [isCreated](const imthttp::CHttpRequest& request){
		return imthttp::ConstResponsePtr(new imthttp::CHttpStreamingResponse(
					imthttp::IProtocolEngine::SC_OK, "text/plain", request.GetProtocolEngine(), 1000,
					[isCreated]() -> imthttp::IResponseBodySourcePtr {
						if (!isCreated){
							throw std::runtime_error("test");
						}

						return imthttp::IResponseBodySourcePtr(new CFailingBodySource);
					}));
	};

	QTcpSocket socket;
	QVERIFY(Connect(socket, server.port));
	socket.write("GET / HTTP/1.1\r\nHost: a\r\n\r\n");
	const QByteArray answer = ReadAll(socket);
	QVERIFY2(answer.startsWith(isCreated ? "HTTP/1.1 200" : "HTTP/1.1 500"), answer.constData());
	QTRY_COMPARE_WITH_TIMEOUT(server.GetServer().GetConnectionCount(), 0, s_timeoutMs);
}


// The WebSocket connections stay when the server moves to another port
void CBeastServerHttpTest::PortChangeTest()
{
	BeastTestServer server;
	WebSocketTestClient client(server.port);
	QTRY_VERIFY_WITH_TIMEOUT(client.IsConnected(), s_timeoutMs);
	client.Init("client");
	QTRY_COMPARE_WITH_TIMEOUT(client.payloads.size(), 1, s_timeoutMs);

	QTcpServer freePort;
	QVERIFY(freePort.listen(QHostAddress::LocalHost, 0));
	const int newPort = freePort.serverPort();

	// The port is taken: the server stays where it is
	{
		istd::CChangeGroup changeGroup(&server.connection.GetImpl());
		server.connection->SetPort(imtcom::IServerConnectionInterface::PT_HTTP, newPort);
		server.connection->SetPort(imtcom::IServerConnectionInterface::PT_WEBSOCKET, newPort);
	}
	QTest::qWait(100);
	QTcpSocket oldSocket;
	QVERIFY(Connect(oldSocket, server.port));

	freePort.close();
	QVERIFY(server.GetServer().StartServer());
	QTcpSocket newSocket;
	QVERIFY(Connect(newSocket, newPort));
	newSocket.write("GET /moved HTTP/1.1\r\nHost: a\r\n\r\n");
	QVERIFY(ReadUntil(newSocket, "/moved|").contains("/moved|"));
	QTcpSocket closedSocket;
	closedSocket.connectToHost(QHostAddress::LocalHost, quint16(server.port));
	QVERIFY(!closedSocket.waitForConnected(3000));

	QVERIFY(server.SendToClient("client", "still here"));
	QTRY_VERIFY_WITH_TIMEOUT(client.payloads.contains("still here"), s_timeoutMs);

	QVERIFY(server.GetServer().StopServer());
	QVERIFY(!server.IsListening());
	QVERIFY(server.GetServer().StartServer());
	QVERIFY(server.IsListening());
}


// The acceptor is opened and closed while clients come: only its strand may use it, a debug build checks that
void CBeastServerHttpTest::PortChangesUnderLoadTest()
{
	BeastTestServer server;
	const int ports[] = {server.port, BeastTestServer::FindFreePort()};

	std::atomic<bool> isStopped{false};
	std::atomic<int> connectedCount{0};
	std::vector<std::thread> clients;
	for (int index = 0; index < 4; ++index){
		clients.emplace_back([&ports, &isStopped, &connectedCount, index](){
			while (!isStopped){
				QTcpSocket socket;
				socket.connectToHost(QHostAddress::LocalHost, quint16(ports[index % 2]));
				if (socket.waitForConnected(100)){
					++connectedCount;
				}
				socket.abort();
			}
		});
	}

	bool isPassed = true;
	for (int round = 1; isPassed && (round <= 60); ++round){
		{
			istd::CChangeGroup changeGroup(&server.connection.GetImpl());
			server.connection->SetPort(imtcom::IServerConnectionInterface::PT_HTTP, ports[round % 2]);
			server.connection->SetPort(imtcom::IServerConnectionInterface::PT_WEBSOCKET, ports[round % 2]);
		}
		isPassed = server.IsListening();
		if (round % 5 == 0){
			isPassed = isPassed && server.GetServer().StopServer() && !server.IsListening() && server.GetServer().StartServer();
		}
		QTest::qWait(10);
	}

	isStopped = true;
	for (std::thread& client : clients){
		client.join();
	}
	QVERIFY(isPassed);
	QVERIFY(connectedCount > 0);

	QTcpSocket socket;
	QVERIFY(Connect(socket, ports[0]));
	socket.write("GET /last HTTP/1.1\r\nHost: a\r\n\r\n");
	QVERIFY(ReadUntil(socket, "/last|").endsWith("/last|"));
}


// The clients that know two servers from their settings find both
// The worker manager has taken the request when its servlet fails: it answers the request and keeps the place of the worker free
void CBeastServerHttpTest::FailedServletCreationTest()
{
	CFailingServletFactory factory;
	icomp::TSimSharedComponentPtr<imthttp::CWorkerManagerComp> workerManager;
	BeastTestServer server([&](BeastTestServer& self){
		workerManager->SetIntAttr("ThreadsLimit", 1);
		workerManager->SetFactory("RequestHandler", &factory);
		workerManager->SetRef("RequestManager", *self.serverPtr);
		workerManager->InitComponent();
		self.requestHandlerSetter = [&](){ self.GetServer().SetRef("HttpRequestHandler", workerManager); };
	});

	QTcpSocket socket;
	QVERIFY(Connect(socket, server.port));
	socket.write("GET /first HTTP/1.1\r\nHost: a\r\n\r\n");
	QVERIFY(ReadUntil(socket, "\r\n\r\n").startsWith("HTTP/1.1 500"));
	socket.write("GET /second HTTP/1.1\r\nHost: a\r\n\r\n");
	QVERIFY(ReadUntil(socket, "/second|").endsWith("/second|"));
	QCOMPARE(factory.callCount.load(), 2);
}


// The setting of a product with one port: the default WebSocket port of its composition is not opened, and none appears with a change
void CBeastServerHttpTest::SinglePortTest()
{
	BeastTestServer server([](BeastTestServer& self){
		self.webSocketPort = BeastTestServer::FindFreePort();
		self.connection->SetBoolAttr("IsSinglePort", true);
	});
	QVERIFY(server.IsListening());
	QVERIFY(server.webSocketPort != server.port);
	QVERIFY(IsPortClosed(server.webSocketPort));
	WebSocketTestClient client(server.port);
	QTRY_VERIFY_WITH_TIMEOUT(client.IsConnected(), s_timeoutMs);

	const int newPort = BeastTestServer::FindFreePort();
	server.connection->SetPort(imtcom::IServerConnectionInterface::PT_WEBSOCKET, server.webSocketPort);
	server.connection->SetPort(imtcom::IServerConnectionInterface::PT_HTTP, newPort);
	QTRY_VERIFY_WITH_TIMEOUT(IsPortClosed(server.port), s_timeoutMs);
	QVERIFY(IsPortClosed(server.webSocketPort));
	WebSocketTestClient next(newPort);
	QTRY_VERIFY_WITH_TIMEOUT(next.IsConnected(), s_timeoutMs);
}


void CBeastServerHttpTest::BusyPortTest_data()
{
	QTest::addColumn<bool>("busyMain");

	QTest::newRow("main") << true;
	QTest::newRow("websocket") << false;
}


void CBeastServerHttpTest::BusyPortTest()
{
	QFETCH(bool, busyMain);

	QTcpServer busy;
	QVERIFY(busy.listen(QHostAddress::LocalHost, 0));
	BeastTestServer server([&](BeastTestServer& self){
		self.webSocketPort = busyMain ? self.port : busy.serverPort();
		if (busyMain){
			self.port = busy.serverPort();
		}
	});
	QVERIFY(!server.IsListening());
	QVERIFY(!server.GetServer().StartServer());
	QVERIFY(IsPortClosed(busyMain ? server.webSocketPort : server.port));

	busy.close();
	QVERIFY(server.GetServer().StartServer());
	QVERIFY(server.IsListening());

	QVERIFY(busy.listen(QHostAddress::LocalHost, 0));
	const int newPort = BeastTestServer::FindFreePort();
	{
		istd::CChangeGroup group(&server.connection.GetImpl());
		server.connection->SetPort(imtcom::IServerConnectionInterface::PT_HTTP, busyMain ? busy.serverPort() : newPort);
		server.connection->SetPort(imtcom::IServerConnectionInterface::PT_WEBSOCKET, busyMain ? newPort : busy.serverPort());
	}
	QVERIFY(!server.GetServer().StartServer());
	QVERIFY(IsPortClosed(newPort));
	QTcpSocket main;
	QTcpSocket webSocket;
	QVERIFY(Connect(main, server.port));
	QVERIFY(Connect(webSocket, server.webSocketPort));
}


void CBeastServerHttpTest::TwoPortsTest()
{
	BeastTestServer server([](BeastTestServer& self){ self.webSocketPort = BeastTestServer::FindFreePort(); });
	QVERIFY(server.webSocketPort != server.port);

	const auto isServed = [](int port){
		QTcpSocket socket;
		if (!Connect(socket, port)){
			return false;
		}
		socket.write("GET /both HTTP/1.1\r\nHost: a\r\n\r\n");
		WebSocketTestClient client(port);

		return ReadUntil(socket, "/both|").contains("/both|") && QTest::qWaitFor([&client](){ return client.IsConnected(); }, s_timeoutMs);
	};
	const auto isClosed = [](int port){
		QTcpSocket socket;
		socket.connectToHost(QHostAddress::LocalHost, quint16(port));

		return !socket.waitForConnected(3000);
	};

	QVERIFY(isServed(server.port));
	QVERIFY(isServed(server.webSocketPort));

	// Only the port that is changed moves
	const int newPort = BeastTestServer::FindFreePort();
	server.connection->SetPort(imtcom::IServerConnectionInterface::PT_WEBSOCKET, newPort);
	QTRY_VERIFY_WITH_TIMEOUT(isServed(newPort), s_timeoutMs);
	QVERIFY(isClosed(server.webSocketPort));
	QVERIFY(isServed(server.port));

	// The HTTP port takes the number of the WebSocket port, one port is left
	server.connection->SetPort(imtcom::IServerConnectionInterface::PT_HTTP, newPort);
	QTRY_VERIFY_WITH_TIMEOUT(isClosed(server.port), s_timeoutMs);
	QVERIFY(isServed(newPort));

	server.connection->SetPort(imtcom::IServerConnectionInterface::PT_WEBSOCKET, server.webSocketPort);
	QTRY_VERIFY_WITH_TIMEOUT(isServed(server.webSocketPort), s_timeoutMs);

	QVERIFY(server.GetServer().StopServer());
	QVERIFY(isClosed(newPort));
	QVERIFY(isClosed(server.webSocketPort));
}


void CBeastServerHttpTest::SecureConnectionTest()
{
	icomp::TSimSharedComponentPtr<CTestSslParamsComp> sslParams;
	icomp::TSimSharedComponentPtr<CBeastSslManagerComp> sslManager;
	sslParams->InitComponent();
	sslParams->enableParam.SetEnabled(true);
	sslManager->InitComponent();

	BeastTestServer server([&](BeastTestServer& self){
		self.GetServer().SetRef("SslConfiguration", sslParams);
		self.GetServer().SetRef("SslConfigurationManager", sslManager);
	});
	QVERIFY(server.IsListening());

	QSslSocket socket;
	socket.setPeerVerifyMode(QSslSocket::VerifyNone);
	socket.connectToHostEncrypted(QStringLiteral("127.0.0.1"), quint16(server.port));
	QVERIFY2(socket.waitForEncrypted(s_timeoutMs), qPrintable(socket.errorString()));
	const QByteArray body(300000, 'b');
	socket.write("POST /secure HTTP/1.1\r\nHost: a\r\nConnection: close\r\nContent-Length: 300000\r\n\r\n" + body);
	const QByteArray answer = ReadAll(socket);
	QVERIFY2(answer.startsWith("HTTP/1.1 200") && answer.endsWith("/secure|" + body), answer.left(300).constData());

	WebSocketTestClient client(server.port, "wss");
	QTRY_VERIFY_WITH_TIMEOUT(client.IsConnected(), s_timeoutMs);
	client.Send("start", "1");
	QTRY_COMPARE_WITH_TIMEOUT(server.webSocketServlet->GetSubscriptionCount(), 1, s_timeoutMs);
	QCOMPARE(server.webSocketServlet->Publish(server.GetServer(), "data"), 1);
	QTRY_COMPARE_WITH_TIMEOUT(client.payloads, QStringList{"data"}, s_timeoutMs);

	// Without the encryption nobody is served
	QTcpSocket plain;
	QVERIFY(Connect(plain, server.port));
	plain.write("GET / HTTP/1.1\r\nHost: a\r\n\r\n");
	QVERIFY(!ReadAll(plain).contains("200"));
}


void CBeastServerHttpTest::UrlSchemeTest_data()
{
	QTest::addColumn<bool>("isSecure");
	QTest::addColumn<QByteArray>("url");

	QTest::newRow("plain") << false << QByteArray("http://host:80/path?a=b");
	QTest::newRow("TLS") << true << QByteArray("https://host:80/path?a=b");
}


// The body comes in parts: the parser sets the scheme with each of them
void CBeastServerHttpTest::UrlSchemeTest()
{
	QFETCH(bool, isSecure);
	QFETCH(QByteArray, url);

	TestEncryption encryption;
	BeastTestServer server(isSecure ? encryption.GetSetup() : BeastTestServer::Setup());
	server.httpServlet->handler = [](const imthttp::CHttpRequest& request){
		return CHttpTestServletComp::CreateResponse(request, "url=" + request.GetUrl().toEncoded() + ";");
	};
	const std::unique_ptr<QTcpSocket> socketPtr = CreateConnection(server.port, isSecure);
	QVERIFY(socketPtr != nullptr);

	for (int round = 0; round < 2; ++round){
		socketPtr->write("POST /path?a=b HTTP/1.1\r\nHost: host:80\r\nContent-Length: 4\r\n\r\nbo");
		QTest::qWait(50);
		socketPtr->write("dy");
		const QByteArray answer = ReadUntil(*socketPtr, ";");
		QVERIFY2(answer.endsWith("url=" + url + ";"), answer.constData());
	}
}


// The client is still sending when it is refused: it has to see the answer, not a broken connection
void CBeastServerHttpTest::TooBigBodyOverTlsTest()
{
	TestEncryption encryption;
	BeastTestServer server([&encryption](BeastTestServer& self){
		encryption.GetSetup()(self);
		self.httpEngine->SetIntAttr("MaxBodySize", 1000);
	});

	for (int round = 0; round < 5; ++round){
		const std::unique_ptr<QTcpSocket> socketPtr = CreateConnection(server.port, true);
		QVERIFY(socketPtr != nullptr);
		socketPtr->write("POST / HTTP/1.1\r\nHost: a\r\nContent-Length: 20000000\r\n\r\n");
		QByteArray answer;
		for (int part = 0; part < 200; ++part){
			socketPtr->write(QByteArray(100000, 'b'));
			socketPtr->waitForBytesWritten(10);
		}
		answer = ReadAll(*socketPtr);
		QVERIFY2(answer.startsWith("HTTP/1.1 413"), answer.left(300).constData());
	}
}


void CBeastServerHttpTest::ContinuedTlsSessionTest_data()
{
	QTest::addColumn<bool>("isTls13");

	QTest::newRow("TLS 1.2") << false;
	QTest::newRow("TLS 1.3") << true;
}


// OpenSSL refuses the sessions that are continued if the clients are checked and the sessions have no context
void CBeastServerHttpTest::ContinuedTlsSessionTest()
{
	QFETCH(bool, isTls13);

	TestEncryption encryption;
	encryption.sslManager->areClientsChecked = true;
	BeastTestServer server(encryption.GetSetup());
	QVERIFY(server.IsListening());

	// It is answered without a servlet, which would need this thread
	const QByteArray data = "something else\r\n\r\n";

	TlsTestClient client(true, isTls13);
	QVERIFY(client.Exchange(server.port, data).startsWith("HTTP/1.1 400"));
	QVERIFY(!client.IsSessionContinued());
	QVERIFY(client.Exchange(server.port, data).startsWith("HTTP/1.1 400"));
	QVERIFY(client.IsSessionContinued());

	TlsTestClient unknownClient(false, isTls13);
	QVERIFY(unknownClient.Exchange(server.port, data).isEmpty());
}


// The server that is asked to be secure does not work without the encryption
void CBeastServerHttpTest::MissingCertificateTest()
{
	icomp::TSimSharedComponentPtr<CTestSslParamsComp> sslParams;
	icomp::TSimSharedComponentPtr<CBeastSslManagerComp> sslManager;
	sslParams->InitComponent();
	sslParams->enableParam.SetEnabled(true);
	sslManager->InitComponent();
	sslManager->hasCertificate = false;

	BeastTestServer server([&](BeastTestServer& self){
		self.GetServer().SetRef("SslConfiguration", sslParams);
		self.GetServer().SetRef("SslConfigurationManager", sslManager);
	});
	QVERIFY(!server.IsListening());
}


// The ports are the same as before the failure
void CBeastServerHttpTest::RepairedCertificateTest()
{
	TestEncryption encryption;
	BeastTestServer server([&encryption](BeastTestServer& self){
		encryption.GetSetup()(self);
		self.webSocketPort = BeastTestServer::FindFreePort();
	});
	QVERIFY(server.IsListening());

	encryption.sslManager->hasCertificate = false;
	NotifySettings(server);
	QVERIFY(!server.IsListening());
	QVERIFY(IsPortClosed(server.port));

	encryption.sslManager->hasCertificate = true;
	NotifySettings(server);
	QVERIFY(server.IsListening());
	QVERIFY(CreateConnection(server.port, true) != nullptr);
	QVERIFY(CreateConnection(server.webSocketPort, true) != nullptr);
}


// The secure server listens for all hosts. Without the encryption it must not, also if it cannot move
void CBeastServerHttpTest::EncryptionIsSwitchedOffTest()
{
	TestEncryption encryption;
	BeastTestServer server(encryption.GetSetup());
	QVERIFY(server.IsListening());

	QTcpServer busyPort;
	QVERIFY(busyPort.listen(QHostAddress::LocalHost, 0));
	encryption.sslParams->enableParam.SetEnabled(false);
	{
		istd::CChangeGroup changeGroup(&server.connection.GetImpl());
		server.connection->SetPort(imtcom::IServerConnectionInterface::PT_HTTP, busyPort.serverPort());
		server.connection->SetPort(imtcom::IServerConnectionInterface::PT_WEBSOCKET, busyPort.serverPort());
	}
	QVERIFY(!server.IsListening());
	QVERIFY(IsPortClosed(server.port));

	// The port is free again
	busyPort.close();
	QVERIFY(server.GetServer().StartServer());
	QTcpSocket socket;
	QVERIFY(Connect(socket, server.connection->GetPort(imtcom::IServerConnectionInterface::PT_HTTP)));
	socket.write("GET /plain HTTP/1.1\r\nHost: a\r\n\r\n");
	QVERIFY(ReadUntil(socket, "/plain|").endsWith("/plain|"));
}


I_ADD_TEST(CBeastServerHttpTest);


