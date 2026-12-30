// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CHttpStreamingResponseTest.h"


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QBuffer>

// ImtCore includes
#include <imthttp/CFileRangeBodySource.h>
#include <imthttp/CHttpStreamingResponse.h>
#include <imthttp/IProtocolEngine.h>


namespace
{


class CEngineStub: virtual public imthttp::IProtocolEngine
{
public:
	// reimplemented (imthttp::IProtocolEngine)
	QByteArray GetProtocolTypeId() const override
	{
		return QByteArrayLiteral("http");
	}

	imthttp::IProtocolEngine::ProtocolPattern GetProtocolPattern() const override
	{
		return imthttp::IProtocolEngine::PP_REQUEST_RESPONSE;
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
				int /*statusCode*/,
				const QByteArray& /*data*/,
				const QByteArray& /*dataTypeId*/) const override
	{
		return nullptr;
	}
};


CEngineStub s_engine;


imthttp::IResponseBodySourcePtr CreateSource(const QByteArray& data)
{
	std::unique_ptr<QBuffer> bufferPtr(new QBuffer());
	bufferPtr->setData(data);
	bufferPtr->open(QIODevice::ReadOnly);

	return imthttp::CFileRangeBodySource::Create(std::move(bufferPtr), 0, data.size());
}


} // namespace


// private slots

void CHttpStreamingResponseTest::DescriptionTest()
{
	const imthttp::CHttpStreamingResponse response(
				imthttp::IProtocolEngine::SC_PARTIAL_CONTENT,
				"application/pdf",
				s_engine,
				1234,
				[](){
		return imthttp::IResponseBodySourcePtr();
	});

	QCOMPARE(response.GetStatusCode(), int(imthttp::IProtocolEngine::SC_PARTIAL_CONTENT));
	QCOMPARE(response.GetDataTypeId(), QByteArray("application/pdf"));
	QCOMPARE(response.GetBodySize(), qint64(1234));
	QVERIFY(&response.GetProtocolEngine() == &s_engine);

	// The body is not in the response
	QVERIFY(response.GetData().isEmpty());
	QVERIFY(response.GetHeaders().isEmpty());
}


void CHttpStreamingResponseTest::HeadersTest()
{
	imthttp::CHttpStreamingResponse response(imthttp::IProtocolEngine::SC_OK, QByteArray(), s_engine, 0, imthttp::CHttpStreamingResponse::SourceFactory());

	imthttp::IResponse::Headers headers;
	headers.insert("ETag", "\"v1\"");
	headers.insert("Content-Range", "bytes 0-9/100");

	response.SetHeaders(headers);

	QCOMPARE(response.GetHeaders(), headers);
}


void CHttpStreamingResponseTest::UnknownBodySizeTest()
{
	// The size that is not known is sent as chunked, see IStreamingResponse::GetBodySize()
	const imthttp::CHttpStreamingResponse response(imthttp::IProtocolEngine::SC_OK, "text/plain", s_engine, -1, imthttp::CHttpStreamingResponse::SourceFactory());

	QCOMPARE(response.GetBodySize(), qint64(-1));
}


void CHttpStreamingResponseTest::SourceIsCreatedByFactoryTest()
{
	int callCount = 0;
	const QByteArray data("0123456789");

	const imthttp::CHttpStreamingResponse response(
				imthttp::IProtocolEngine::SC_OK,
				"text/plain",
				s_engine,
				data.size(),
				[&callCount, data](){
		++callCount;

		return CreateSource(data);
	});

	// The source is not created before the body is sent
	QCOMPARE(callCount, 0);

	imthttp::IResponseBodySourcePtr sourcePtr = response.CreateBodySource();
	QVERIFY(sourcePtr);
	QCOMPARE(callCount, 1);

	QByteArray part;
	QCOMPARE(sourcePtr->Read(part, 100), imthttp::IResponseBodySource::RR_DATA);
	QCOMPARE(part, data);

	// Every call creates a new source
	imthttp::IResponseBodySourcePtr otherSourcePtr = response.CreateBodySource();
	QVERIFY(otherSourcePtr);
	QCOMPARE(callCount, 2);
}


void CHttpStreamingResponseTest::NoSourceTest()
{
	// The source cannot be created (for example, the file cannot be opened): the server answers 500
	const imthttp::CHttpStreamingResponse failing(
				imthttp::IProtocolEngine::SC_OK,
				"text/plain",
				s_engine,
				10,
				[](){
		return imthttp::IResponseBodySourcePtr();
	});

	QVERIFY(!failing.CreateBodySource());

	// No function at all is the same
	const imthttp::CHttpStreamingResponse withoutFactory(imthttp::IProtocolEngine::SC_OK, "text/plain", s_engine, 10, imthttp::CHttpStreamingResponse::SourceFactory());

	QVERIFY(!withoutFactory.CreateBodySource());
}


void CHttpStreamingResponseTest::SourceDoesNotNeedResponseTest()
{
	const QByteArray data("0123456789");

	std::unique_ptr<imthttp::CHttpStreamingResponse> responsePtr(new imthttp::CHttpStreamingResponse(
				imthttp::IProtocolEngine::SC_OK,
				"text/plain",
				s_engine,
				data.size(),
				[data](){
		return CreateSource(data);
	}));

	imthttp::IResponseBodySourcePtr sourcePtr = responsePtr->CreateBodySource();
	QVERIFY(sourcePtr);

	// The server can destroy the response, when the source is created: the source has its own data
	responsePtr.reset();

	QByteArray part;
	QCOMPARE(sourcePtr->Read(part, 100), imthttp::IResponseBodySource::RR_DATA);
	QCOMPARE(part, data);
}


void CHttpStreamingResponseTest::SentAsStreamingResponseTest()
{
	// The server sends the response through the interface
	const imthttp::ConstResponsePtr responsePtr(new imthttp::CHttpStreamingResponse(
				imthttp::IProtocolEngine::SC_OK,
				"text/plain",
				s_engine,
				5,
				[](){
		return CreateSource("hello");
	}));

	const auto* streamingPtr = dynamic_cast<const imthttp::IStreamingResponse*>(responsePtr.GetPtr());
	QVERIFY(streamingPtr != nullptr);
	QCOMPARE(streamingPtr->GetBodySize(), qint64(5));
	QVERIFY(streamingPtr->CreateBodySource());
}


I_ADD_TEST(CHttpStreamingResponseTest);
