// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CObjectUpdateRevisionTest.h"


// ACF includes
#include <icomp/CComponentBase.h>
#include <icomp/TSimComponentWrap.h>
#include <iprm/CTextParam.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtbase/CObjectCollection.h>
#include <imtbase/COperationContext.h>
#include <imtbase/COperationDescription.h>
#include <imtbase/IOperationContextController.h>
#include <imtgql/CGqlRequest.h>
#include <imtservergql/CObjectCollectionControllerCompBase.h>


namespace
{


// One object with revisions; each write makes a new one
class CRevisionCollectionComp:
			public icomp::CComponentBase,
			public imtbase::CObjectCollection
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(CRevisionCollectionComp)
		I_REGISTER_INTERFACE(imtbase::IObjectCollection);
	I_END_COMPONENT

	qint64 revision = 3;
	QString name = QStringLiteral("Object");

	QVariant GetElementInfo(const Id& /*elementId*/, int infoType, ilog::IMessageConsumer* /*logPtr*/) const override
	{
		return infoType == EIT_NAME ? QVariant(name) : QVariant();
	}

	bool SetElementName(const Id& /*elementId*/, const QString& newName, ilog::IMessageConsumer* /*logPtr*/) override
	{
		name = newName;

		return true;
	}

	bool GetObjectData(const Id& /*objectId*/, DataPtr& dataPtr, const iprm::IParamsSet* /*dataConfigurationPtr*/) const override
	{
		dataPtr = DataPtr(new iprm::CTextParam);

		return true;
	}

	bool SetObjectData(
				const Id& /*objectId*/,
				const istd::IChangeable& /*object*/,
				istd::IChangeable::CompatibilityMode /*mode*/,
				const imtbase::IOperationContext* /*operationContextPtr*/) override
	{
		++revision;

		return true;
	}
};


// Tells the changed attributes of an update, as a change generator does
class CContextControllerComp: public icomp::CComponentBase, virtual public imtbase::IOperationContextController
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(CContextControllerComp)
		I_REGISTER_INTERFACE(imtbase::IOperationContextController);
	I_END_COMPONENT

	QByteArray changedKey;

	imtbase::IOperationContext* CreateOperationContext(
				const QByteArray& operationTypeId,
				const QByteArray& /*objectId*/,
				const istd::IChangeable* /*objectPtr*/,
				const iprm::IParamsSet* /*paramsPtr*/) override
	{
		auto* contextPtr = new imtbase::COperationContext;
		if (operationTypeId == "Update" && !changedKey.isEmpty()){
			imtbase::COperationDescription change;
			change.SetKey(changedKey);
			contextPtr->GetChangesCollection()->InsertNewObject("OperationInfo", QString(), QString(), &change);
		}

		return contextPtr;
	}
};


class CRevisionControllerComp: public imtservergql::CObjectCollectionControllerCompBase
{
public:
	typedef imtservergql::CObjectCollectionControllerCompBase BaseClass;
	I_BEGIN_COMPONENT(CRevisionControllerComp)
	I_END_COMPONENT

	using BaseClass::UpdateObject;

protected:
	bool CreateRepresentationFromObject(
				const istd::IChangeable& /*data*/,
				const QByteArray& /*objectTypeId*/,
				const imtgql::CGqlRequest& /*gqlRequest*/,
				QJsonObject& dataObj,
				QString& /*errorMessage*/) const override
	{
		dataObj.insert(QStringLiteral("name"), QStringLiteral("Object"));

		return true;
	}

	bool UpdateObjectFromRequest(const imtgql::CGqlRequest& /*gqlRequest*/, istd::IChangeable& /*object*/, QString& /*errorMessage*/) const override
	{
		return true;
	}
};


struct CFixture
{
	icomp::TSimSharedComponentPtr<CRevisionCollectionComp> collection;
	icomp::TSimSharedComponentPtr<CContextControllerComp> contextController;
	icomp::TSimSharedComponentPtr<CRevisionControllerComp> controller;

	CFixture()
	{
		collection->InitComponent();
		contextController->InitComponent();
		controller->SetIdAttr("CollectionId", QByteArrayLiteral("Objects"));
		controller->SetRef("ObjectCollection", collection);
		controller->SetRef("OperationContextController", contextController);
		controller->InitComponent();
	}
};


} // namespace


// private slots

void CObjectUpdateRevisionTest::RenamingUpdateIsOneRevisionTest_data()
{
	QTest::addColumn<QByteArray>("changedKey");
	QTest::addColumn<qint64>("revision");

	QTest::newRow("the update tells the new name") << QByteArrayLiteral("Name") << qint64(4);
	QTest::newRow("the update tells another change only") << QByteArrayLiteral("Email") << qint64(5);
}


void CObjectUpdateRevisionTest::RenamingUpdateIsOneRevisionTest()
{
	QFETCH(QByteArray, changedKey);
	QFETCH(qint64, revision);

	CFixture fixture;
	fixture.contextController->changedKey = changedKey;

	imtgql::CGqlParamObject input;
	input.InsertParam("id", QVariant(QStringLiteral("object")));
	input.InsertParam("name", QVariant(QStringLiteral("New name")));
	imtgql::CGqlRequest request;
	request.AddParam("input", input);

	QString errorMessage;
	fixture.controller->UpdateObject(request, errorMessage);
	QVERIFY2(errorMessage.isEmpty(), qPrintable(errorMessage));
	QCOMPARE(fixture.collection->name, QStringLiteral("New name"));
	QCOMPARE(fixture.collection->revision, revision);
}


I_ADD_TEST(CObjectUpdateRevisionTest);


