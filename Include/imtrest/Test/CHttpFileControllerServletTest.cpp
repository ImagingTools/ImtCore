// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CHttpFileControllerServletTest.h"


// Qt includes
#include <QtCore/QBuffer>

// ACF includes
#include <icomp/CComponentBase.h>
#include <icomp/TSimComponentWrap.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtrest/CHttpFileControllerServletComp.h>
#include <imtrest/CHttpProtocolEngineComp.h>
#include <imtrest/CHttpRequest.h>
#include <imtrest/IBinaryDataController.h>
#include <imtrest/IProtocolEngine.h>


namespace
{


// The storage that has every file already, or none
class CControllerComp: public icomp::CComponentBase, virtual public imtrest::IBinaryDataController
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CControllerComp);
		I_REGISTER_INTERFACE(imtrest::IBinaryDataController);
	I_END_COMPONENT;

	bool hasFile = false;
	mutable QByteArray storedData;

	// reimplemented (imtrest::IBinaryDataController)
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


struct CFixture
{
	icomp::TSimSharedComponentPtr<CControllerComp> controller;
	icomp::TSimSharedComponentPtr<imtrest::CHttpProtocolEngineComp> engine;
	icomp::TSimSharedComponentPtr<imtrest::CHttpFileControllerServletComp> servlet;

	explicit CFixture(bool hasFile)
	{
		controller->InitComponent();
		controller->hasFile = hasFile;
		engine->InitComponent();
		servlet->SetIdAttr("CommandId", "files/*");
		servlet->InsertMultiRef("BinaryDataControllers", controller);
		servlet->InitComponent();
	}

	/**
		\return The status of the answer, or -1 if there is none.
	*/
	int Post(const QByteArray& target, QByteArray& body)
	{
		imtrest::CHttpRequest request(servlet.GetImpl(), engine.GetImpl());

		QBuffer buffer;
		buffer.setData("POST " + target + " HTTP/1.1\r\nHost: localhost\r\nContent-Length: 4\r\n\r\ndata");
		if (!buffer.open(QIODevice::ReadOnly) || !request.ParseDeviceData(buffer)){
			return -1;
		}

		const imtrest::ConstResponsePtr response = servlet->ProcessRequest(request);
		if (!response.IsValid()){
			return -1;
		}

		body = response->GetData();

		return response->GetStatusCode();
	}
};


} // namespace


// private slots

void CHttpFileControllerServletTest::NewFileIsStoredTest()
{
	CFixture fixture(false);
	QByteArray body;
	QCOMPARE(fixture.Post("/files/data.txt", body), int(imtrest::IProtocolEngine::SC_OK));
	QCOMPARE(body, QByteArray("data.txt"));
	QCOMPARE(fixture.controller->storedData, QByteArray("data"));
}


void CHttpFileControllerServletTest::NameOfAnExistingFileIsEscapedTest()
{
	CFixture fixture(true);
	QByteArray body;
	QCOMPARE(fixture.Post("/files/%3Cimg%20src=x%20onerror=alert(1)%3E", body), int(imtrest::IProtocolEngine::SC_CONFLICT));
	QVERIFY(!body.contains("<img"));
	QVERIFY(body.contains("<p>&lt;img"));
}


I_ADD_TEST(CHttpFileControllerServletTest);


