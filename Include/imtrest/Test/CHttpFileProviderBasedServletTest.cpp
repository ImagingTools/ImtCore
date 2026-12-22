// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CHttpFileProviderBasedServletTest.h"


// Qt includes
#include <QtCore/QBuffer>

// ACF includes
#include <icomp/CComponentBase.h>
#include <icomp/TSimComponentWrap.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtrest/CHttpFileProviderBasedServletComp.h>
#include <imtrest/CHttpProtocolEngineComp.h>
#include <imtrest/CHttpRequest.h>
#include <imtrest/IBinaryDataProvider.h>
#include <imtrest/IProtocolEngine.h>


namespace
{


// The provider of one file, which keeps the range it was asked for
class CProviderComp: public icomp::CComponentBase, virtual public imtrest::IBinaryDataProvider
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CProviderComp);
		I_REGISTER_INTERFACE(imtrest::IBinaryDataProvider);
	I_END_COMPONENT;

	mutable int callCount = 0;
	mutable qint64 position = 0;
	mutable qint64 maxLength = 0;

	// reimplemented (imtrest::IBinaryDataProvider)
	virtual bool GetData(QByteArray& data, const QByteArray& dataId, qint64 readFromPosition, qint64 readMaxLength) const override
	{
		++callCount;
		position = readFromPosition;
		maxLength = readMaxLength;

		if (dataId != QByteArrayLiteral("data.txt")){
			return false;
		}

		data = QByteArrayLiteral("data");

		return true;
	}
};


struct CFixture
{
	icomp::TSimSharedComponentPtr<CProviderComp> provider;
	icomp::TSimSharedComponentPtr<imtrest::CHttpProtocolEngineComp> engine;
	icomp::TSimSharedComponentPtr<imtrest::CHttpFileProviderBasedServletComp> servlet;

	CFixture()
	{
		provider->InitComponent();
		engine->InitComponent();
		servlet->SetIdAttr("CommandId", "files/*");
		servlet->InsertMultiRef("BinaryDataProviders", provider);
		servlet->InitComponent();
	}

	/**
		\return The status of the answer, or -1 if there is none.
	*/
	int Get(const QByteArray& target, QByteArray* bodyPtr = nullptr)
	{
		imtrest::CHttpRequest request(servlet.GetImpl(), engine.GetImpl());

		QBuffer buffer;
		buffer.setData("GET " + target + " HTTP/1.1\r\nHost: localhost\r\n\r\n");
		if (!buffer.open(QIODevice::ReadOnly) || !request.ParseDeviceData(buffer)){
			return -1;
		}

		const imtrest::ConstResponsePtr response = servlet->ProcessRequest(request);

		if (!response.IsValid()){
			return -1;
		}

		if (bodyPtr != nullptr){
			*bodyPtr = response->GetData();
		}

		return response->GetStatusCode();
	}
};


} // namespace


// private slots

void CHttpFileProviderBasedServletTest::ValidRangeReachesTheProviderTest_data()
{
	QTest::addColumn<QByteArray>("query");
	QTest::addColumn<qint64>("position");
	QTest::addColumn<qint64>("maxLength");

	QTest::newRow("no range") << QByteArray() << qint64(0) << qint64(-1);
	QTest::newRow("position") << QByteArray("?Offset=5") << qint64(5) << qint64(-1);
	QTest::newRow("limit") << QByteArray("?Limit=7") << qint64(0) << qint64(7);
	QTest::newRow("position and limit") << QByteArray("?Offset=5&Limit=7") << qint64(5) << qint64(7);
	QTest::newRow("beginning") << QByteArray("?Offset=0") << qint64(0) << qint64(-1);
	QTest::newRow("negative limit is up to the end") << QByteArray("?Limit=-1") << qint64(0) << qint64(-1);
}


void CHttpFileProviderBasedServletTest::ValidRangeReachesTheProviderTest()
{
	QFETCH(QByteArray, query);
	QFETCH(qint64, position);
	QFETCH(qint64, maxLength);

	CFixture fixture;
	QCOMPARE(fixture.Get("/files/data.txt" + query), int(imtrest::IProtocolEngine::SC_OK));
	QCOMPARE(fixture.provider->callCount, 1);
	QCOMPARE(fixture.provider->position, position);
	QCOMPARE(fixture.provider->maxLength, maxLength);
}


void CHttpFileProviderBasedServletTest::InvalidRangeIsRefusedTest_data()
{
	QTest::addColumn<QByteArray>("query");

	QTest::newRow("negative position") << QByteArray("?Offset=-1");
	QTest::newRow("position is a text") << QByteArray("?Offset=abc");
	QTest::newRow("position with a text") << QByteArray("?Offset=5abc");
	QTest::newRow("empty position") << QByteArray("?Offset=");
	QTest::newRow("position out of the numbers") << QByteArray("?Offset=99999999999999999999");
	QTest::newRow("zero limit") << QByteArray("?Limit=0");
	QTest::newRow("limit is a text") << QByteArray("?Limit=abc");
	QTest::newRow("empty limit") << QByteArray("?Limit=");
	QTest::newRow("valid position, invalid limit") << QByteArray("?Offset=5&Limit=abc");
}


void CHttpFileProviderBasedServletTest::InvalidRangeIsRefusedTest()
{
	QFETCH(QByteArray, query);

	CFixture fixture;
	QCOMPARE(fixture.Get("/files/data.txt" + query), int(imtrest::IProtocolEngine::SC_BAD_REQUEST));
	QCOMPARE(fixture.provider->callCount, 0);
}


void CHttpFileProviderBasedServletTest::MissingFileIsNotFoundTest()
{
	CFixture fixture;
	QCOMPARE(fixture.Get("/files/missing.txt"), int(imtrest::IProtocolEngine::SC_NOT_FOUND));
	QCOMPARE(fixture.provider->callCount, 1);
}


void CHttpFileProviderBasedServletTest::NameOfAMissingFileIsEscapedTest()
{
	CFixture fixture;
	QByteArray body;
	QCOMPARE(fixture.Get("/files/%3Cimg%20src=x%20onerror=alert(1)%3E", &body), int(imtrest::IProtocolEngine::SC_NOT_FOUND));
	QVERIFY(!body.contains("<img"));
	QVERIFY(body.contains("&lt;img"));
}


I_ADD_TEST(CHttpFileProviderBasedServletTest);


