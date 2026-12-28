// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CWorkerTest.h"


// STL includes
#include <atomic>
#include <stdexcept>

// Qt includes
#include <QtCore/QMap>
#include <QtCore/QMutex>
#include <QtCore/QThread>

// ACF includes
#include <icomp/CComponentBase.h>
#include <icomp/TSimComponentWrap.h>
#include <icomp/TSimComponentsFactory.h>

// ImtCore includes
#include <imthttp/CHttpRequest.h>
#include <imthttp/CHttpResponse.h>
#include <imthttp/CTcpRequest.h>
#include <imthttp/CWorker.h>
#include <imthttp/CWorkerManagerComp.h>
#include <imthttp/IProtocolEngine.h>
#include <imthttp/IResponseDispatcher.h>
#include <imthttp/ProtocolTypeIds.h>


namespace
{


/**
	Engine that creates the responses like the engines of the protocols do, it counts the created responses.
*/
class CProtocolEngineStub: virtual public imthttp::IProtocolEngine
{
public:
	explicit CProtocolEngineStub(const QByteArray& protocolTypeId, bool isResponseCreated = true)
		:m_protocolTypeId(protocolTypeId),
		m_isResponseCreated(isResponseCreated)
	{
	}

	mutable int createResponseCount = 0;

	// reimplemented (imthttp::IProtocolEngine)
	QByteArray GetProtocolTypeId() const override
	{
		return m_protocolTypeId;
	}

	imthttp::IProtocolEngine::ProtocolPattern GetProtocolPattern() const override
	{
		return (m_protocolTypeId == imthttp::ProtocolTypeIds::s_http) ? PP_REQUEST_RESPONSE : PP_STREAMING;
	}

	const iser::IVersionInfo* GetProtocolVersion() const override
	{
		return nullptr;
	}

	bool GetProtocolStatusCode(int /*statusCode*/, int& /*protocolStatusCode*/, QByteArray& /*statusCodeLiteral*/) const override
	{
		return false;
	}

	imthttp::IRequestUniquePtr CreateRequest(const imthttp::IRequestServlet& /*requestHandler*/) const override
	{
		return nullptr;
	}

	imthttp::IRequestUniquePtr CreateRequestForSend(
				const imthttp::IRequestServlet& /*requestHandler*/,
				int /*statusCode*/,
				const QByteArray& /*data*/,
				const QByteArray& /*dataTypeId*/) const override
	{
		return nullptr;
	}

	imthttp::IResponseUniquePtr CreateResponse(
				const imthttp::IRequest& /*request*/,
				int statusCode,
				const QByteArray& data,
				const QByteArray& dataTypeId) const override
	{
		++createResponseCount;

		if (!m_isResponseCreated){
			return nullptr;
		}

		return new imthttp::CHttpResponse(statusCode, data, dataTypeId, *this);
	}

private:
	QByteArray m_protocolTypeId;
	bool m_isResponseCreated;
};


/**
	Servlet with the behavior that is set by the test.
*/
class CServletStub: virtual public imthttp::IRequestServlet
{
public:
	enum Mode
	{
		M_RESPONSE,
		M_NO_RESPONSE,
		M_STD_EXCEPTION,
		M_UNKNOWN_EXCEPTION
	};

	explicit CServletStub(const imthttp::IProtocolEngine& engine, Mode mode = M_RESPONSE)
		:m_engine(engine),
		m_mode(mode)
	{
	}

	void SetMode(Mode mode)
	{
		m_mode = mode;
	}

	mutable int callCount = 0;
	mutable const imthttp::IRequest* lastRequestPtr = nullptr;
	mutable QByteArray lastSubCommandId;

	// reimplemented (imthttp::IRequestServlet)
	bool IsCommandSupported(const QByteArray& /*commandId*/) const override
	{
		return true;
	}

	imthttp::ConstResponsePtr ProcessRequest(const imthttp::IRequest& request, const QByteArray& subCommandId) const override
	{
		++callCount;
		lastRequestPtr = &request;
		lastSubCommandId = subCommandId;

		switch (m_mode){
		case M_NO_RESPONSE:
			return imthttp::ConstResponsePtr();

		case M_STD_EXCEPTION:
			throw std::runtime_error("failure of the servlet");

		case M_UNKNOWN_EXCEPTION:
			throw 42;

		case M_RESPONSE:
			break;
		}

		return imthttp::ConstResponsePtr(new imthttp::CHttpResponse(imthttp::IProtocolEngine::SC_OK, "result", "text/plain", m_engine));
	}

private:
	const imthttp::IProtocolEngine& m_engine;
	Mode m_mode;
};


const QByteArray s_subCommandId("sub");


/**
	Servlet that the manager of the workers creates for each of them. It remembers the requests with their sub-commands.
*/
class CRecordingServletComp: public icomp::CComponentBase, virtual public imthttp::IRequestServlet
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CRecordingServletComp);
		I_REGISTER_INTERFACE(imthttp::IRequestServlet);
	I_END_COMPONENT;

	static QMutex s_mutex;
	static QMap<QByteArray, QByteArray> s_subCommands; // Command-ID -> Sub-command-ID

	// reimplemented (imthttp::IRequestServlet)
	bool IsCommandSupported(const QByteArray& /*commandId*/) const override
	{
		return true;
	}

	imthttp::ConstResponsePtr ProcessRequest(const imthttp::IRequest& request, const QByteArray& subCommandId) const override
	{
		// The next requests are in the queue meanwhile
		QThread::msleep(50);

		QMutexLocker locker(&s_mutex);

		s_subCommands.insert(request.GetCommandId(), subCommandId);

		return imthttp::ConstResponsePtr(new imthttp::CHttpResponse(imthttp::IProtocolEngine::SC_OK, QByteArray(), QByteArray(), request.GetProtocolEngine()));
	}
};


QMutex CRecordingServletComp::s_mutex;
QMap<QByteArray, QByteArray> CRecordingServletComp::s_subCommands;


class CResponseDispatcherComp: public icomp::CComponentBase, virtual public imthttp::IResponseDispatcher
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CResponseDispatcherComp);
		I_REGISTER_INTERFACE(imthttp::IResponseDispatcher);
	I_END_COMPONENT;

	mutable std::atomic<int> responseCount{0};

	// reimplemented (imthttp::IResponseDispatcher)
	bool SendResponse(const QByteArray& /*requestId*/, imthttp::ConstResponsePtr& /*response*/) const override
	{
		++responseCount;

		return true;
	}

	bool SendRequest(const QByteArray& /*requestId*/, imthttp::ConstRequestPtr& /*request*/) const override
	{
		return false;
	}
};


} // namespace


// private slots

void CWorkerTest::ResponseOfServletIsReturnedTest()
{
	CProtocolEngineStub engine("http");
	CServletStub servlet(engine);
	imthttp::CHttpRequest request(servlet, engine);

	const imthttp::ConstResponsePtr response = imthttp::CWorker::ExecuteServlet(&servlet, request, QByteArray());

	QVERIFY(response.IsValid());
	QCOMPARE(response->GetStatusCode(), int(imthttp::IProtocolEngine::SC_OK));
	QCOMPARE(response->GetData(), QByteArray("result"));

	// The engine is not needed, the response is not replaced:
	QCOMPARE(engine.createResponseCount, 0);
}


void CWorkerTest::ServletGetsRequestAndSubCommandTest()
{
	CProtocolEngineStub engine("http");
	CServletStub servlet(engine);
	imthttp::CHttpRequest request(servlet, engine);

	imthttp::CWorker::ExecuteServlet(&servlet, request, s_subCommandId);

	QCOMPARE(servlet.lastRequestPtr, static_cast<const imthttp::IRequest*>(&request));
	QCOMPARE(servlet.lastSubCommandId, s_subCommandId);
}


void CWorkerTest::ServletIsCalledOnceTest()
{
	CProtocolEngineStub engine("http");

	// A failed request is not repeated, it can have side effects:
	for (CServletStub::Mode mode: {CServletStub::M_RESPONSE, CServletStub::M_NO_RESPONSE, CServletStub::M_STD_EXCEPTION, CServletStub::M_UNKNOWN_EXCEPTION}){
		CServletStub servlet(engine, mode);
		imthttp::CHttpRequest request(servlet, engine);

		imthttp::CWorker::ExecuteServlet(&servlet, request, QByteArray());

		QCOMPARE(servlet.callCount, 1);
	}
}


void CWorkerTest::ExceptionGetsInternalErrorTest()
{
	CProtocolEngineStub engine("http");
	CServletStub servlet(engine, CServletStub::M_STD_EXCEPTION);
	imthttp::CHttpRequest request(servlet, engine);

	// The exception does not leave the call, so it cannot stop the thread of the worker:
	const imthttp::ConstResponsePtr response = imthttp::CWorker::ExecuteServlet(&servlet, request, QByteArray());

	QVERIFY(response.IsValid());
	QCOMPARE(response->GetStatusCode(), int(imthttp::IProtocolEngine::SC_INTERNAL_SERVER_ERROR));
	QCOMPARE(servlet.callCount, 1);
}


void CWorkerTest::UnknownExceptionGetsInternalErrorTest()
{
	CProtocolEngineStub engine("http");
	CServletStub servlet(engine, CServletStub::M_UNKNOWN_EXCEPTION);
	imthttp::CHttpRequest request(servlet, engine);

	const imthttp::ConstResponsePtr response = imthttp::CWorker::ExecuteServlet(&servlet, request, QByteArray());

	QVERIFY(response.IsValid());
	QCOMPARE(response->GetStatusCode(), int(imthttp::IProtocolEngine::SC_INTERNAL_SERVER_ERROR));
}


void CWorkerTest::NoResponseGetsInternalErrorTest()
{
	CProtocolEngineStub engine("http");
	CServletStub servlet(engine, CServletStub::M_NO_RESPONSE);
	imthttp::CHttpRequest request(servlet, engine);

	// A servlet that returns nothing would leave the client without the response:
	const imthttp::ConstResponsePtr response = imthttp::CWorker::ExecuteServlet(&servlet, request, QByteArray());

	QVERIFY(response.IsValid());
	QCOMPARE(response->GetStatusCode(), int(imthttp::IProtocolEngine::SC_INTERNAL_SERVER_ERROR));
}


void CWorkerTest::MissingServletGetsInternalErrorTest()
{
	CProtocolEngineStub engine("http");
	CServletStub servlet(engine);
	imthttp::CHttpRequest request(servlet, engine);

	const imthttp::ConstResponsePtr response = imthttp::CWorker::ExecuteServlet(nullptr, request, QByteArray());

	QVERIFY(response.IsValid());
	QCOMPARE(response->GetStatusCode(), int(imthttp::IProtocolEngine::SC_INTERNAL_SERVER_ERROR));
	QCOMPARE(servlet.callCount, 0);
}


void CWorkerTest::InternalErrorResponseHasNoContentTest()
{
	CProtocolEngineStub engine("http");
	CServletStub servlet(engine, CServletStub::M_STD_EXCEPTION);
	imthttp::CHttpRequest request(servlet, engine);

	const imthttp::ConstResponsePtr response = imthttp::CWorker::ExecuteServlet(&servlet, request, QByteArray());

	// The text of the exception can have the internals of the server, so the client does not get it:
	QVERIFY(response.IsValid());
	QVERIFY(response->GetData().isEmpty());
	QVERIFY(response->GetDataTypeId().isEmpty());
}


void CWorkerTest::InternalErrorResponseUsesEngineOfRequestTest()
{
	CProtocolEngineStub engine("http");
	CServletStub servlet(engine);
	imthttp::CHttpRequest request(servlet, engine);

	const imthttp::ConstResponsePtr response = imthttp::CWorker::CreateInternalErrorResponse(request);

	QVERIFY(response.IsValid());
	QCOMPARE(engine.createResponseCount, 1);
	QCOMPARE(&response->GetProtocolEngine(), static_cast<const imthttp::IProtocolEngine*>(&engine));
}


void CWorkerTest::FailureDoesNotAffectNextRequestTest()
{
	CProtocolEngineStub engine("http");
	CServletStub servlet(engine, CServletStub::M_STD_EXCEPTION);
	imthttp::CHttpRequest request(servlet, engine);

	imthttp::ConstResponsePtr response = imthttp::CWorker::ExecuteServlet(&servlet, request, QByteArray());
	QCOMPARE(response->GetStatusCode(), int(imthttp::IProtocolEngine::SC_INTERNAL_SERVER_ERROR));

	// The servlet is not marked as broken, the next request is processed as usual:
	servlet.SetMode(CServletStub::M_RESPONSE);

	response = imthttp::CWorker::ExecuteServlet(&servlet, request, QByteArray());

	QVERIFY(response.IsValid());
	QCOMPARE(response->GetStatusCode(), int(imthttp::IProtocolEngine::SC_OK));
	QCOMPARE(servlet.callCount, 2);
}


void CWorkerTest::EngineWithoutResponseTest()
{
	CProtocolEngineStub engine("http", false);
	CServletStub servlet(engine, CServletStub::M_STD_EXCEPTION);
	imthttp::CHttpRequest request(servlet, engine);

	// If the engine cannot create the response, the result is an invalid pointer and not a crash:
	const imthttp::ConstResponsePtr response = imthttp::CWorker::ExecuteServlet(&servlet, request, QByteArray());

	QVERIFY(!response.IsValid());
	QCOMPARE(engine.createResponseCount, 1);
}


void CWorkerTest::FailureOfOtherProtocolHasNoResponseTest_data()
{
	QTest::addColumn<int>("mode");

	QTest::newRow("exception") << int(CServletStub::M_STD_EXCEPTION);
	QTest::newRow("unknown exception") << int(CServletStub::M_UNKNOWN_EXCEPTION);
	QTest::newRow("no response") << int(CServletStub::M_NO_RESPONSE);
}


void CWorkerTest::FailureOfOtherProtocolHasNoResponseTest()
{
	QFETCH(int, mode);

	// A message of a channel can have no response or many, an invented response would break the channel:
	CProtocolEngineStub engine("tcp");
	CServletStub servlet(engine, CServletStub::Mode(mode));
	imthttp::CTcpRequest request(servlet, engine);

	const imthttp::ConstResponsePtr response = imthttp::CWorker::ExecuteServlet(&servlet, request, QByteArray());

	QVERIFY(!response.IsValid());
	QCOMPARE(engine.createResponseCount, 0);
}


void CWorkerTest::ResponseOfOtherProtocolIsReturnedTest()
{
	CProtocolEngineStub engine("tcp");
	CServletStub servlet(engine);
	imthttp::CTcpRequest request(servlet, engine);

	const imthttp::ConstResponsePtr response = imthttp::CWorker::ExecuteServlet(&servlet, request, QByteArray());

	QVERIFY(response.IsValid());
	QCOMPARE(response->GetStatusCode(), int(imthttp::IProtocolEngine::SC_OK));
}


void CWorkerTest::CreateInternalErrorResponseOfOtherProtocolTest()
{
	CProtocolEngineStub engine("ws");
	CServletStub servlet(engine);
	imthttp::CTcpRequest request(servlet, engine);

	QVERIFY(!imthttp::CWorker::CreateInternalErrorResponse(request).IsValid());
	QCOMPARE(engine.createResponseCount, 0);
}


// A request that waits is processed after another one ends: with its own sub-command, not with the one of the request that has ended
void CWorkerTest::QueuedRequestKeepsItsSubCommandTest()
{
	CRecordingServletComp::s_subCommands.clear();

	CProtocolEngineStub engine(imthttp::ProtocolTypeIds::s_http);
	icomp::TSimSharedComponentPtr<CResponseDispatcherComp> dispatcher;
	dispatcher->InitComponent();
	icomp::TSimComponentsFactory<CRecordingServletComp> servletFactory;

	icomp::TSimComponentWrap<imthttp::CWorkerManagerComp> manager;
	manager.SetFactory("RequestHandler", &servletFactory);
	manager.SetRef("RequestManager", dispatcher);
	manager.SetIntAttr("ThreadsLimit", 1);
	manager.InitComponent();

	QMap<QByteArray, QByteArray> expected;
	for (int index = 0; index < 4; ++index){
		const QByteArray commandId = "/command" + QByteArray::number(index);
		const QByteArray subCommandId = "sub" + QByteArray::number(index);
		expected.insert(commandId, subCommandId);

		// The manager deletes the request
		imthttp::CHttpRequest* requestPtr = new imthttp::CHttpRequest(manager, engine);
		requestPtr->SetCommandId(commandId);
		manager.ProcessRequest(*requestPtr, subCommandId);
	}

	QTRY_COMPARE_WITH_TIMEOUT(dispatcher->responseCount.load(), 4, 10000);
	QMutexLocker locker(&CRecordingServletComp::s_mutex);
	QCOMPARE(CRecordingServletComp::s_subCommands, expected);
}


I_ADD_TEST(CWorkerTest);


