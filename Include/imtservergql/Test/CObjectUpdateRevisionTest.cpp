// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CObjectUpdateRevisionTest.h"


// ACF includes
#include <icomp/CComponentBase.h>
#include <icomp/TSimComponentWrap.h>
#include <iprm/CTextParam.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtbase/CObjectCollection.h>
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
	icomp::TSimSharedComponentPtr<CRevisionControllerComp> controller;

	CFixture()
	{
		collection->InitComponent();
		controller->SetIdAttr("CollectionId", QByteArrayLiteral("Objects"));
		controller->SetRef("ObjectCollection", collection);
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


I_ADD_TEST(CObjectUpdateRevisionTest);


