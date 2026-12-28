// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CStoredParamTypeTest.h"


// STL includes
#include <functional>

// Qt includes
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QUrl>

// ACF includes
#include <ifile/CFileNameParam.h>
#include <iprm/CEnableableParam.h>
#include <iprm/CIdParam.h>
#include <iprm/CNameParam.h>
#include <iprm/COptionsManager.h>
#include <iprm/CSelectionParam.h>
#include <iprm/CTextParam.h>

// ACF-Solutions includes
#include <imeas/CGeneralNumericConstraints.h>
#include <imeas/CSimpleNumericValue.h>

// ImtCore includes
#include <imtapp/CSchedulerParams.h>
#include <imtbase/CUrlParam.h>
#include <imtcom/CServerConnectionInterfaceParam.h>
#include <imtdb/CDatabaseAccessSettings.h>
#include <imtdb/CStandardParamTypes.h>

// Test includes
#include "CTestParams.h"


namespace
{


typedef std::shared_ptr<iser::ISerializable> ParamPtr;


/// Creates for each type a parameter with its defaults or one with other values
class CTestParamFactory
{
public:
	CTestParamFactory();

	QByteArrayList GetTypeIds() const
	{
		return m_factories.keys();
	}

	ParamPtr CreateParam(const QByteArray& typeId, bool isChanged) const
	{
		return m_factories.value(typeId)(isChanged);
	}

private:
	QMap<QByteArray, std::function<ParamPtr(bool)>> m_factories;
};


CTestParamFactory::CTestParamFactory()
{
	m_factories["Text"] = [](bool isChanged){
		auto paramPtr = std::make_shared<iprm::CTextParam>();
		paramPtr->SetText(isChanged ? QString::fromUtf8("Gr\xc3\xbc\xc3\x9f" "e \"1\"\n") : QString());

		return paramPtr;
	};
	m_factories["Name"] = [](bool isChanged){
		auto paramPtr = std::make_shared<iprm::CNameParam>();
		paramPtr->SetName(isChanged ? "Name 1" : "");

		return paramPtr;
	};
	m_factories["Id"] = [](bool isChanged){
		auto paramPtr = std::make_shared<iprm::CIdParam>();
		paramPtr->SetId(isChanged ? "Id1" : "");

		return paramPtr;
	};
	m_factories["Enableable"] = [](bool isChanged){
		auto paramPtr = std::make_shared<iprm::CEnableableParam>();
		paramPtr->SetEnabled(isChanged);

		return paramPtr;
	};
	m_factories["Selection"] = [](bool isChanged){
		auto paramPtr = std::make_shared<iprm::CSelectionParam>();
		paramPtr->SetSelectedOptionIndex(isChanged ? 2 : -1);

		return paramPtr;
	};
	m_factories["Number"] = [](bool isChanged){
		auto paramPtr = std::make_shared<imeas::CSimpleNumericValue>();
		imath::CVarVector values(2);
		values[0] = isChanged ? 0.1 : 0;
		values[1] = isChanged ? -1e-9 : 0;
		paramPtr->SetValues(values);

		return paramPtr;
	};
	m_factories["FileName"] = [](bool isChanged){
		auto paramPtr = std::make_shared<ifile::CFileNameParam>();
		paramPtr->SetPath(isChanged ? "C:/Data/file.txt" : "");

		return paramPtr;
	};
	m_factories["Url"] = [](bool isChanged){
		auto paramPtr = std::make_shared<imtbase::CUrlParam>();
		paramPtr->SetUrl(isChanged ? QUrl("https://example.com:8443/a%20b?x=1") : QUrl());

		return paramPtr;
	};
	m_factories["TracingLevel"] = [](bool isChanged){
		auto paramPtr = std::make_shared<CTestTracingParam>();
		paramPtr->SetTracingLevel(isChanged ? 3 : -1);

		return paramPtr;
	};
	m_factories["Schedule"] = [](bool isChanged){
		auto paramPtr = std::make_shared<imtapp::CSchedulerParams>();
		if (isChanged){
			paramPtr->SetStartTime(QDateTime(QDate(2026, 1, 31), QTime(4, 30)));
			paramPtr->SetInterval(86400);
		}

		return paramPtr;
	};
	m_factories["DatabaseAccess"] = [](bool isChanged){
		auto paramPtr = std::make_shared<imtdb::CDatabaseAccessSettings>();
		if (isChanged){
			paramPtr->SetHost("db.example.com");
			paramPtr->SetPort(5433);
			paramPtr->SetDatabaseName("product");
			paramPtr->SetDatabasePath("/data/product.db");
			paramPtr->SetUserName("user");
			paramPtr->SetConnectionFlags(imtdb::IDatabaseLoginSettings::COF_SSL);
		}

		return paramPtr;
	};
	m_factories["ServerConnection"] = [](bool isChanged){
		auto paramPtr = std::make_shared<imtcom::CServerConnectionInterfaceParam>();
		paramPtr->RegisterProtocol(imtcom::IServerConnectionInterface::PT_HTTP);
		paramPtr->RegisterProtocol(imtcom::IServerConnectionInterface::PT_WEBSOCKET);
		if (isChanged){
			paramPtr->SetHost("server.example.com");
			paramPtr->SetPort(imtcom::IServerConnectionInterface::PT_HTTP, 8080);
			paramPtr->SetPath(imtcom::IServerConnectionInterface::PT_HTTP, "product");
			paramPtr->SetConnectionFlags(imtcom::IServerConnectionInterface::CF_SECURE | imtcom::IServerConnectionInterface::CF_WEBSOCKET_SAME_ORIGIN);
		}

		return paramPtr;
	};
}


} // anonymous namespace


void CStoredParamTypeTest::EveryVersionHasSchemaTest()
{
	const imtdb::CStandardParamTypes types;
	QVERIFY(!types.GetTypes().empty());

	QSet<QByteArray> typeIds;
	for (const imtdb::CStoredParamTypes::TypePtr& typePtr : types.GetTypes()){
		QVERIFY(!typeIds.contains(typePtr->GetTypeId()));
		typeIds.insert(typePtr->GetTypeId());

		QVERIFY(typePtr->GetVersion() >= 1);
		for (int version = 1; version <= typePtr->GetVersion(); ++version){
			const imtbase::CJsonSchema* schemaPtr = typePtr->GetSchema(version);
			QVERIFY2((schemaPtr != nullptr) && schemaPtr->IsValid(), typePtr->GetTypeId().constData());
		}

		QVERIFY(typePtr->GetSchema(typePtr->GetVersion() + 1) == nullptr);
	}
}


void CStoredParamTypeTest::ValueIsCopiedTest_data()
{
	QTest::addColumn<QByteArray>("typeId");

	const QByteArrayList typeIds = CTestParamFactory().GetTypeIds();
	for (const QByteArray& typeId : typeIds){
		QTest::newRow(typeId.constData()) << typeId;
	}
}


void CStoredParamTypeTest::ValueIsCopiedTest()
{
	QFETCH(QByteArray, typeId);

	const imtdb::CStandardParamTypes types;
	const CTestParamFactory factory;

	for (const bool isChanged : {true, false}){
		const ParamPtr sourcePtr = factory.CreateParam(typeId, isChanged);
		const imtdb::IStoredParamType* typePtr = types.FindType(*sourcePtr);
		QVERIFY(typePtr != nullptr);
		QCOMPARE(typePtr->GetTypeId(), typeId);

		QJsonObject value;
		QVERIFY(typePtr->GetValue(*sourcePtr, value));

		QString errorMessage;
		QVERIFY2(typePtr->GetSchema(typePtr->GetVersion())->Check(value, errorMessage), qPrintable(errorMessage));

		// As it comes from the database
		const QJsonObject storedValue = QJsonDocument::fromJson(QJsonDocument(value).toJson(QJsonDocument::Compact)).object();

		const ParamPtr targetPtr = factory.CreateParam(typeId, !isChanged);
		QJsonObject targetValue;
		QVERIFY(typePtr->GetValue(*targetPtr, targetValue));
		QVERIFY(targetValue != value);

		QVERIFY2(typePtr->SetValue(*targetPtr, storedValue, errorMessage), qPrintable(errorMessage));
		QVERIFY(typePtr->GetValue(*targetPtr, targetValue));
		QCOMPARE(targetValue, value);
	}
}


void CStoredParamTypeTest::EveryTypeIsTestedTest()
{
	const imtdb::CStandardParamTypes types;
	const QByteArrayList typeIds = CTestParamFactory().GetTypeIds();
	for (const imtdb::CStoredParamTypes::TypePtr& typePtr : types.GetTypes()){
		QVERIFY2(typeIds.contains(typePtr->GetTypeId()), typePtr->GetTypeId().constData());
	}
}


void CStoredParamTypeTest::SelectionIsStoredByOptionIdTest()
{
	const imtdb::CStandardParamTypes types;

	iprm::COptionsManager options;
	QVERIFY(options.InsertOption("First", "first"));
	QVERIFY(options.InsertOption("Second", "second"));

	iprm::CSelectionParam param;
	param.SetSelectionConstraints(&options);
	QVERIFY(param.SetSelectedOptionIndex(1));

	const imtdb::IStoredParamType* typePtr = types.FindType(param);
	QVERIFY(typePtr != nullptr);

	QJsonObject value;
	QVERIFY(typePtr->GetValue(param, value));
	QCOMPARE(value, QJsonObject({{"optionId", "second"}}));

	// A new version of the program has another order
	iprm::COptionsManager newOptions;
	QVERIFY(newOptions.InsertOption("Second", "second"));
	QVERIFY(newOptions.InsertOption("New", "new"));
	QVERIFY(newOptions.InsertOption("First", "first"));

	iprm::CSelectionParam newParam;
	newParam.SetSelectionConstraints(&newOptions);

	QString errorMessage;
	QVERIFY2(typePtr->SetValue(newParam, value, errorMessage), qPrintable(errorMessage));
	QCOMPARE(newParam.GetSelectedOptionIndex(), 0);
}


void CStoredParamTypeTest::SelectionOfRemovedOptionIsRefusedTest()
{
	const imtdb::CStandardParamTypes types;

	iprm::COptionsManager options;
	QVERIFY(options.InsertOption("First", "first"));

	iprm::CSelectionParam param;
	param.SetSelectionConstraints(&options);
	QVERIFY(param.SetSelectedOptionIndex(0));

	QString errorMessage;
	QVERIFY(!types.FindType(param)->SetValue(param, QJsonObject({{"optionId", "second"}}), errorMessage));
	QVERIFY(errorMessage.contains("second"));
	QCOMPARE(param.GetSelectedOptionIndex(), 0);
}


void CStoredParamTypeTest::ListOfOptionsIsNotSelectionTest()
{
	// The options themselves would be lost
	const iprm::COptionsManager options;

	QVERIFY(imtdb::CStandardParamTypes().FindType(options) == nullptr);
}


void CStoredParamTypeTest::NumberIsMigratedFromTextTest()
{
	const imtdb::CStandardParamTypes types;
	const imeas::CSimpleNumericValue param;
	const imtdb::IStoredParamType* typePtr = types.FindType(param);

	QByteArray typeId = "Text";
	int version = 1;
	QJsonObject value({{"text", " 12.5 "}});
	QVERIFY(typePtr->MigrateValue(typeId, version, value));
	QCOMPARE(typeId, QByteArray("Number"));
	QCOMPARE(version, 1);
	QCOMPARE(value, QJsonObject({{"values", QJsonArray({12.5})}}));

	const QStringList notNumbers = {"", "twelve", "nan", "inf"};
	for (const QString& text : notNumbers){
		typeId = "Text";
		value = QJsonObject({{"text", text}});
		QVERIFY2(!typePtr->MigrateValue(typeId, version, value), qPrintable(text));
		QCOMPARE(typeId, QByteArray("Text"));
		QCOMPARE(value, QJsonObject({{"text", text}}));
	}
}


void CStoredParamTypeTest::NumberIsLimitedByConstraintsTest()
{
	const imtdb::CStandardParamTypes types;

	CTestNumberParam param(istd::CRange(1, 10));

	QString errorMessage;
	QVERIFY2(types.FindType(param)->SetValue(param, QJsonObject({{"values", QJsonArray({200})}}), errorMessage), qPrintable(errorMessage));
	QCOMPARE(param.GetValues()[0], 10.0);
}


void CStoredParamTypeTest::DatabasePasswordIsNotStoredTest()
{
	const imtdb::CStandardParamTypes types;

	imtdb::CDatabaseAccessSettings param;
	const imtdb::IStoredParamType* typePtr = types.FindType(param);
	QVERIFY(typePtr->GetLostContent(param).isEmpty());

	param.SetPassword("confidential");

	QJsonObject value;
	QVERIFY(typePtr->GetValue(param, value));
	QVERIFY(!QJsonDocument(value).toJson().contains("confidential"));

	// No secret store is used here, so the password would be lost
	const QString lostContent = typePtr->GetLostContent(param);
	QVERIFY(!lostContent.isEmpty());
	QVERIFY(!lostContent.contains("confidential"));
}


I_ADD_TEST(CStoredParamTypeTest);


