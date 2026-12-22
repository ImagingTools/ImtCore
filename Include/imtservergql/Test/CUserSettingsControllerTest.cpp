// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CUserSettingsControllerTest.h"


// Qt includes
#include <QtCore/QJsonObject>

// ACF includes
#include <icomp/CComponentBase.h>
#include <icomp/TSimComponentsFactory.h>
#include <icomp/TSimComponentWrap.h>
#include <iprm/CParamsSet.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CUserInfo.h>
#include <imtauth/CUserSettings.h>
#include <imtauthgql/CUserSettingsControllerComp.h>
#include <imtbase/CObjectCollection.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>
#include <imtservergql/CUserSettingsControllerComp.h>


namespace
{


const QByteArray s_userId = QByteArrayLiteral("carol");


class CSettingsComp: public icomp::CComponentBase, public imtauth::CUserSettings
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(CSettingsComp)
		I_REGISTER_INTERFACE(imtauth::IUserSettings);
	I_END_COMPONENT

	CSettingsComp()
	{
		m_settingsPtr = iprm::IParamsSetSharedPtr::CreateFromUnique(iprm::IParamsSetUniquePtr(new iprm::CParamsSet()));
	}
};


// The settings of the users, which can refuse to be written
class CSettingsCollectionComp: public icomp::CComponentBase, public imtbase::CObjectCollection
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(CSettingsCollectionComp)
		I_REGISTER_INTERFACE(imtbase::IObjectCollection);
	I_END_COMPONENT

	bool hasSettings = false;
	bool isWritable = true;
	int updateCount = 0;
	int insertCount = 0;

	bool GetObjectData(const Id& objectId, DataPtr& dataPtr, const iprm::IParamsSet* /*dataConfigurationPtr*/) const override
	{
		if (!hasSettings || objectId != s_userId){
			return false;
		}

		istd::IChangeableUniquePtr settingsPtr(new CSettingsComp());
		dataPtr.FromUnique(std::move(settingsPtr));

		return true;
	}

	bool SetObjectData(const Id& objectId, const istd::IChangeable& /*object*/, CompatibilityMode /*mode*/, const imtbase::IOperationContext* /*operationContextPtr*/) override
	{
		++updateCount;

		return isWritable && objectId == s_userId;
	}

	Id InsertNewObject(
				const QByteArray& typeId,
				const QString& /*name*/,
				const QString& /*description*/,
				const istd::IChangeable* /*defaultValuePtr*/,
				const Id& proposedElementId,
				const idoc::IDocumentMetaInfo* /*dataMetaInfoPtr*/,
				const idoc::IDocumentMetaInfo* /*elementMetaInfoPtr*/,
				const imtbase::IOperationContext* /*operationContextPtr*/) override
	{
		++insertCount;

		// The SQL collection of the settings knows this one type only
		return isWritable && typeId == "UserSettings" ? proposedElementId : Id();
	}
};


class CRepresentationComp: public icomp::CComponentBase, virtual public imtserverapp::IRepresentationController
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(CRepresentationComp)
		I_REGISTER_INTERFACE(imtserverapp::IRepresentationController);
	I_END_COMPONENT

	QByteArray GetModelId() const override
	{
		return QByteArray();
	}

	bool IsModelSupported(const istd::IChangeable& /*dataModel*/) const override
	{
		return true;
	}

	bool GetRepresentationFromDataModel(const istd::IChangeable& /*dataModel*/, QJsonObject& /*representation*/, const iprm::IParamsSet* /*paramsPtr*/) const override
	{
		return true;
	}

	bool GetDataModelFromRepresentation(const QJsonObject& /*representation*/, istd::IChangeable& /*dataModel*/) const override
	{
		return true;
	}
};


class CServerControllerComp: public imtservergql::CUserSettingsControllerComp
{
public:
	typedef imtservergql::CUserSettingsControllerComp BaseClass;
	I_BEGIN_COMPONENT(CServerControllerComp)
	I_END_COMPONENT

	using BaseClass::UpdateModelFromRepresentation;
};


class CAuthControllerComp: public imtauthgql::CUserSettingsControllerComp
{
public:
	typedef imtauthgql::CUserSettingsControllerComp BaseClass;
	I_BEGIN_COMPONENT(CAuthControllerComp)
	I_END_COMPONENT

	using BaseClass::UpdateModelFromRepresentation;
};


struct CResult
{
	bool isSaved = false;
	int updateCount = 0;
	int insertCount = 0;
};


template <class Controller>
CResult SaveSettings(bool hasSettings, bool isWritable)
{
	icomp::TSimSharedComponentPtr<CSettingsCollectionComp> collection;
	collection->InitComponent();
	collection->hasSettings = hasSettings;
	collection->isWritable = isWritable;

	icomp::TSimSharedComponentPtr<CRepresentationComp> representation;
	representation->InitComponent();

	icomp::TSimComponentsFactory<CSettingsComp> settingsFactory;
	icomp::TSimSharedComponentPtr<Controller> controller;
	controller->SetRef("UserSettingsRepresentationController", representation);
	controller->SetRef("UserSettingsCollection", collection);
	controller->SetFactory("UserSettingsFactory", &settingsFactory);
	controller->InitComponent();

	imtauth::CUserInfo user;
	user.SetId(s_userId);
	imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
	contextPtr->SetUserInfo(&user);
	imtgql::CGqlRequest request;
	request.SetGqlContext(imtgql::IGqlContextSharedPtr::CreateFromUnique(std::move(contextPtr)));

	CResult retVal;
	retVal.isSaved = controller->UpdateModelFromRepresentation(request, QJsonObject());
	retVal.updateCount = collection->updateCount;
	retVal.insertCount = collection->insertCount;

	return retVal;
}


void AddControllerRows()
{
	QTest::addColumn<bool>("isAuthController");
	QTest::addColumn<bool>("hasSettings");

	QTest::newRow("server, new settings") << false << false;
	QTest::newRow("server, stored settings") << false << true;
	QTest::newRow("authorization, new settings") << true << false;
	QTest::newRow("authorization, stored settings") << true << true;
}


} // namespace


// private slots

void CUserSettingsControllerTest::SettingsAreStoredTest_data()
{
	AddControllerRows();
}


void CUserSettingsControllerTest::SettingsAreStoredTest()
{
	QFETCH(bool, isAuthController);
	QFETCH(bool, hasSettings);

	const CResult result = isAuthController ? SaveSettings<CAuthControllerComp>(hasSettings, true) : SaveSettings<CServerControllerComp>(hasSettings, true);
	QVERIFY(result.isSaved);
	QCOMPARE(result.updateCount, hasSettings ? 1 : 0);
	QCOMPARE(result.insertCount, hasSettings ? 0 : 1);
}


void CUserSettingsControllerTest::RefusedSettingsAreReportedTest_data()
{
	AddControllerRows();
}


void CUserSettingsControllerTest::RefusedSettingsAreReportedTest()
{
	QFETCH(bool, isAuthController);
	QFETCH(bool, hasSettings);

	const CResult result = isAuthController ? SaveSettings<CAuthControllerComp>(hasSettings, false) : SaveSettings<CServerControllerComp>(hasSettings, false);
	QVERIFY(!result.isSaved);
	QCOMPARE(result.updateCount + result.insertCount, 1);
}


I_ADD_TEST(CUserSettingsControllerTest);


