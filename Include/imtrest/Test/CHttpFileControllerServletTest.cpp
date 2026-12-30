// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CHttpFileControllerServletTest.h"


// Qt includes
#include <QtCore/QBuffer>

// ACF includes
#include <icomp/CComponentBase.h>
#include <icomp/TSimComponentWrap.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtbase/IBinaryDataController.h>
#include <imtbase/IBinaryDataProvider.h>
#include <imthttp/CHttpProtocolEngineComp.h>
#include <imthttp/CHttpRequest.h>
#include <imthttp/IProtocolEngine.h>
#include <imtrest/CHttpFileControllerServletComp.h>


namespace
{


// The storage that has every file already, or none
class CControllerComp: public icomp::CComponentBase, virtual public imtbase::IBinaryDataController
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CControllerComp);
		I_REGISTER_INTERFACE(imtbase::IBinaryDataController);
	I_END_COMPONENT;

	bool hasFile = false;
	mutable QByteArray storedData;

	// reimplemented (imtbase::IBinaryDataController)
	virtual bool SetData(const QByteArray& data, QByteArray& /*dataId*/) const override
	{
		if (hasFile){
			return false;
		}

		storedData = data;

		return true;
	}

	virtual bool RemoveData(const QByteArray& /*dataId*/) const override
	{
		return hasFile;
	}

	virtual bool EnsureDataExists(const QByteArray& /*dataId*/) const override
	{
		return hasFile;
	}
};


// Has every file but "missing"
class CProviderComp: public icomp::CComponentBase, virtual public imtbase::IBinaryDataProvider
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CProviderComp);
		I_REGISTER_INTERFACE(imtbase::IBinaryDataProvider);
	I_END_COMPONENT;

	// reimplemented (imtbase::IBinaryDataProvider)
	virtual bool GetData(QByteArray& data, const QByteArray& dataId, qint64 /*readFromPosition*/, qint64 /*readMaxLength*/) const override
	{
		data = "data";

		return dataId != "missing";
	}
};


struct CFixture
{
	icomp::TSimSharedComponentPtr<CControllerComp> controller;
	icomp::TSimSharedComponentPtr<CProviderComp> provider;
	icomp::TSimSharedComponentPtr<imthttp::CHttpProtocolEngineComp> engine;
	icomp::TSimSharedComponentPtr<imtrest::CHttpFileControllerServletComp> servlet;

	explicit CFixture(bool hasFile)
	{
		controller->InitComponent();
		controller->hasFile = hasFile;
		provider->InitComponent();
		engine->InitComponent();
		servlet->SetIdAttr("CommandId", "files/*");
		servlet->InsertMultiRef("BinaryDataControllers", controller);
		servlet->InsertMultiRef("BinaryDataProviders", provider);
		servlet->InitComponent();
	}

	/**
		\return The status of the answer, or -1 if there is none.
	*/
	int Post(const QByteArray& target, QByteArray& body)
	{
		imthttp::CHttpRequest request(servlet.GetImpl(), engine.GetImpl());

		QBuffer buffer;
		buffer.setData("POST " + target + " HTTP/1.1\r\nHost: localhost\r\nContent-Length: 4\r\n\r\ndata");
		if (!buffer.open(QIODevice::ReadOnly) || !request.ParseDeviceData(buffer)){
			return -1;
		}

		const imthttp::ConstResponsePtr response = servlet->ProcessRequest(request);
		if (!response.IsValid()){
			return -1;
		}

		body = response->GetData();

		return response->GetStatusCode();
	}

	imthttp::ConstResponsePtr Get(const QByteArray& target)
	{
		imthttp::CHttpRequest request(servlet.GetImpl(), engine.GetImpl());

		QBuffer buffer;
		buffer.setData("GET " + target + " HTTP/1.1\r\nHost: localhost\r\n\r\n");
		if (!buffer.open(QIODevice::ReadOnly) || !request.ParseDeviceData(buffer)){
			return imthttp::ConstResponsePtr();
		}

		return servlet->ProcessRequest(request);
	}
};


} // namespace


// private slots

void CHttpFileControllerServletTest::NewFileIsStoredTest()
{
	CFixture fixture(false);
	QByteArray body;
	QCOMPARE(fixture.Post("/files/data.txt", body), int(imthttp::IProtocolEngine::SC_OK));
	QCOMPARE(body, QByteArray("data.txt"));
	QCOMPARE(fixture.controller->storedData, QByteArray("data"));
}


void CHttpFileControllerServletTest::NameOfAnExistingFileIsEscapedTest()
{
	CFixture fixture(true);
	QByteArray body;
	QCOMPARE(fixture.Post("/files/%3Cimg%20src=x%20onerror=alert(1)%3E", body), int(imthttp::IProtocolEngine::SC_CONFLICT));
	QVERIFY(!body.contains("<img"));
	QVERIFY(body.contains("<p>&lt;img"));
}


void CHttpFileControllerServletTest::UploadedPageIsNotShownInPlaceTest_data()
{
	QTest::addColumn<QByteArray>("target");
	QTest::addColumn<bool>("isShown");

	QTest::newRow("web page") << QByteArray("/files/id.html") << false;
	QTest::newRow("XHTML page") << QByteArray("/files/id.xht") << false;
	QTest::newRow("XML") << QByteArray("/files/id.xml") << false;
	QTest::newRow("vector picture") << QByteArray("/files/id.svg") << false;
	QTest::newRow("unknown type") << QByteArray("/files/id.exe") << false;
	QTest::newRow("no suffix") << QByteArray("/files/id") << false;
	QTest::newRow("picture") << QByteArray("/files/id.png") << true;
	QTest::newRow("PDF") << QByteArray("/files/id.pdf") << true;
	QTest::newRow("plain text") << QByteArray("/files/id.txt") << true;
}


void CHttpFileControllerServletTest::UploadedPageIsNotShownInPlaceTest()
{
	QFETCH(QByteArray, target);
	QFETCH(bool, isShown);

	CFixture fixture(true);
	const imthttp::ConstResponsePtr response = fixture.Get(target);
	QVERIFY(response.IsValid());
	QCOMPARE(response->GetStatusCode(), int(imthttp::IProtocolEngine::SC_OK));
	QCOMPARE(response->GetData(), QByteArray("data"));

	const imthttp::IResponse::Headers headers = response->GetHeaders();
	QCOMPARE(headers.value("x-content-type-options"), QByteArray("nosniff"));
	QCOMPARE(headers.value("content-disposition"), isShown ? QByteArray() : QByteArray("attachment"));
}


void CHttpFileControllerServletTest::AnswerForMissingFileIsNoDownloadTest()
{
	CFixture fixture(true);
	const imthttp::ConstResponsePtr response = fixture.Get("/files/missing");
	QVERIFY(response.IsValid());
	QCOMPARE(response->GetStatusCode(), int(imthttp::IProtocolEngine::SC_NOT_FOUND));
	QVERIFY(!response->GetHeaders().contains("content-disposition"));
}


I_ADD_TEST(CHttpFileControllerServletTest);


