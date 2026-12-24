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
#include <imtbase/IRevisionStateProvider.h>
#include <imtgql/CGqlRequest.h>
#include <imtservergql/CObjectCollectionControllerCompBase.h>


namespace
{


// One object with revisions; each write makes a new one
class CRevisionCollectionComp:
			public icomp::CComponentBase,
			public imtbase::CObjectCollection,
			virtual public imtbase::IRevisionStateProvider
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

	bool GetRevisionState(const QByteArray& /*objectId*/, imtbase::IUpdateRevisionBase::RevisionState& state) const override
	{
		state.currentRevision = revision;
		state.lastRevision = revision;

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

	using BaseClass::GetObjectFromRequest;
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

	static imtgql::CGqlRequest CreateRequest(const QString& sourceRevision)
	{
		imtgql::CGqlParamObject input;
		input.InsertParam("id", QVariant(QStringLiteral("object")));
		if (!sourceRevision.isEmpty()){
			input.InsertParam("sourceRevision", QVariant(sourceRevision));
		}

		imtgql::CGqlRequest request;
		request.AddParam("input", input);

		return request;
	}

	QString Update(const QString& sourceRevision, QString& errorMessage)
	{
		return GetRevision(controller->UpdateObject(CreateRequest(sourceRevision), errorMessage));
	}

	static QString GetRevision(const QJsonObject& response)
	{
		return response.value(QStringLiteral("data")).toObject().value(QStringLiteral("sourceRevision")).toString();
	}
};


} // namespace


// private slots

void CObjectUpdateRevisionTest::RepresentationTellsTheRevisionTest()
{
	CFixture fixture;

	QString errorMessage;
	QVERIFY(CFixture::GetRevision(fixture.controller->GetObjectFromRequest(CFixture::CreateRequest(QString()), errorMessage)).isEmpty());
	QVERIFY2(errorMessage.isEmpty(), qPrintable(errorMessage));

	imtgql::CGqlParamObject input;
	input.InsertParam("id", QVariant(QStringLiteral("object")));
	input.InsertParam("includeSourceRevision", QVariant(true));
	imtgql::CGqlRequest request;
	request.AddParam("input", input);

	const QJsonObject response = fixture.controller->GetObjectFromRequest(request, errorMessage);
	QVERIFY2(errorMessage.isEmpty(), qPrintable(errorMessage));
	QCOMPARE(CFixture::GetRevision(response), QStringLiteral("3.3"));
}


void CObjectUpdateRevisionTest::UpdateFromTheStoredRevisionTellsTheNewOneTest()
{
	CFixture fixture;

	QString errorMessage;
	const QString newRevision = fixture.Update(QStringLiteral("3.3"), errorMessage);

	QVERIFY2(errorMessage.isEmpty(), qPrintable(errorMessage));
	QCOMPARE(newRevision, QStringLiteral("4.4"));

	// The same user goes on with the document
	fixture.Update(newRevision, errorMessage);
	QVERIFY2(errorMessage.isEmpty(), qPrintable(errorMessage));
	QCOMPARE(fixture.collection->revision, qint64(5));
}


void CObjectUpdateRevisionTest::UpdateFromAnOlderRevisionIsRefusedTest()
{
	CFixture fixture;

	QString errorMessage;
	fixture.Update(QStringLiteral("2.2"), errorMessage);

	QVERIFY(errorMessage.contains(QStringLiteral("changed in the meantime")));
	QCOMPARE(fixture.collection->revision, qint64(3));
}


void CObjectUpdateRevisionTest::UpdateWithoutARevisionIsWrittenTest()
{
	CFixture fixture;

	QString errorMessage;
	const QString newRevision = fixture.Update(QString(), errorMessage);

	QVERIFY2(errorMessage.isEmpty(), qPrintable(errorMessage));
	QCOMPARE(fixture.collection->revision, qint64(4));
	QCOMPARE(newRevision, QStringLiteral("4.4"));
}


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


