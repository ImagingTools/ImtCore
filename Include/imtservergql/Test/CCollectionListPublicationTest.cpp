// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CCollectionListPublicationTest.h"


// ACF includes
#include <icomp/CComponentBase.h>
#include <icomp/TSimComponentWrap.h>
#include <iprm/TParamsPtr.h>
#include <istd/TSingleFactory.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CUserInfo.h>
#include <imtauth/IDocumentPublication.h>
#include <imtauth/ITenantFilterParam.h>
#include <imtbase/CObjectCollection.h>
#include <imtcol/IDocumentIdFilter.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>
#include <imtservergql/CObjectCollectionControllerCompBase.h>
#include <imtservergql/DocumentSharing.h>


namespace
{


/**
	A collection of the organization of the request: its own documents are the ones of ownIds. The owner check of the
	controller counts the documents of the scope Own among the ones it asks for.
*/
class COwnerCollectionComp: public icomp::CComponentBase, public imtbase::CObjectCollection
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(COwnerCollectionComp)
		I_REGISTER_INTERFACE(imtbase::IObjectCollection);
	I_END_COMPONENT

	QByteArrayList ownIds;

	int GetElementsCount(const iprm::IParamsSet* selectionParamsPtr, ilog::IMessageConsumer* logPtr) const override
	{
		iprm::TParamsPtr<imtauth::ITenantFilterParam> tenantFilterPtr(selectionParamsPtr, QByteArrayLiteral("TenantFilter"), false);
		QT_WARNING_PUSH
		QT_WARNING_DISABLE_DEPRECATED
		iprm::TParamsPtr<imtcol::IDocumentIdFilter> documentIdFilterPtr(selectionParamsPtr, QByteArrayLiteral("DocumentIdFilter"), false);
		if (!tenantFilterPtr.IsValid() || !documentIdFilterPtr.IsValid() || tenantFilterPtr->GetSharingScope() != imtauth::SS_OWN){
			return imtbase::CObjectCollection::GetElementsCount(selectionParamsPtr, logPtr);
		}

		int count = 0;
		for (const QByteArray& documentId : documentIdFilterPtr->GetDocumentIds()){
			if (ownIds.contains(documentId)){
				++count;
			}
		}
		QT_WARNING_POP

		return count;
	}
};


class CTestPublicationComp: public icomp::CComponentBase, public imtauth::IDocumentPublication
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(CTestPublicationComp)
		I_REGISTER_INTERFACE(imtauth::IDocumentPublication);
	I_END_COMPONENT

	Publications publications;
	mutable int readsCount = 0;

	bool GetPublications(const QByteArrayList& documentIds, Publications& result) const override
	{
		++readsCount;
		for (const QByteArray& documentId : documentIds){
			if (publications.contains(documentId)){
				result.insert(documentId, publications.value(documentId));
			}
		}

		return true;
	}

	bool PublishDocuments(const QByteArrayList& /*documentIds*/, const PublicationInfo& /*publicationInfo*/, const imtbase::IOperationContext* /*operationContextPtr*/) override
	{
		return false;
	}

	bool WithdrawDocuments(const QByteArrayList& /*documentIds*/, const imtbase::IOperationContext* /*operationContextPtr*/) override
	{
		return false;
	}
};


class CListControllerComp: public imtservergql::CObjectCollectionControllerCompBase
{
public:
	typedef imtservergql::CObjectCollectionControllerCompBase BaseClass;
	I_BEGIN_COMPONENT(CListControllerComp)
	I_END_COMPONENT

	using BaseClass::GetObjectListFromRequest;
};


/**
	The documents of the organization A: "own-public" and "own-private" are its own, "their-read-only" and "their-editable"
	are public documents of another organization.
*/
struct CFixture
{
	icomp::TSimSharedComponentPtr<COwnerCollectionComp> collection;
	icomp::TSimSharedComponentPtr<CTestPublicationComp> publication;
	icomp::TSimSharedComponentPtr<CListControllerComp> controller;

	explicit CFixture(bool withPublication)
	{
		collection->InitComponent();
		collection->RegisterFactory<istd::TSingleFactory<istd::IChangeable, imtauth::CUserInfo>>(QByteArrayLiteral("User"));
		imtauth::CUserInfo object;
		for (const QByteArray& objectId : {QByteArrayLiteral("own-public"), QByteArrayLiteral("own-private"), QByteArrayLiteral("their-read-only"), QByteArrayLiteral("their-editable")}){
			collection->InsertNewObject("User", QString::fromUtf8(objectId), "", &object, objectId);
		}
		collection->ownIds = {"own-public", "own-private"};

		publication->InitComponent();
		imtauth::IDocumentPublication::PublicationInfo editableInfo;
		editableInfo.isReadOnly = false;
		editableInfo.isRemovable = true;
		publication->publications.insert("own-public", imtauth::IDocumentPublication::PublicationInfo());
		publication->publications.insert("their-read-only", imtauth::IDocumentPublication::PublicationInfo());
		publication->publications.insert("their-editable", editableInfo);

		controller->SetIdAttr("CollectionId", QByteArrayLiteral("Accounts"));
		controller->SetBoolAttr("TenantFilterEnabled", true);
		controller->SetRef("ObjectCollection", collection);
		if (withPublication){
			controller->SetRef("DocumentPublication", publication);
		}
		controller->InitComponent();
	}

	// The items of the list for a member of the organization A, by their ids
	QMap<QString, QJsonObject> GetItems()
	{
		imtgql::CGqlRequest request;
		qsizetype errorPosition = -1;
		if (!request.ParseQuery(QByteArrayLiteral("{\"query\": \"query AccountsList { AccountsList { items { id } } }\"}"), errorPosition)){
			return QMap<QString, QJsonObject>();
		}

		imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
		contextPtr->SetUserId(QByteArrayLiteral("carol"));
		contextPtr->SetTenantId(QByteArrayLiteral("A"));
		request.SetGqlContext(imtgql::IGqlContextSharedPtr::CreateFromUnique(std::move(contextPtr)));

		QString errorMessage;
		const QJsonObject rootObj = controller->GetObjectListFromRequest(request, errorMessage);

		QMap<QString, QJsonObject> retVal;
		const QJsonArray items = rootObj.value(QStringLiteral("data")).toObject().value(QStringLiteral("items")).toArray();
		for (const QJsonValue& item : items){
			retVal.insert(item.toObject().value(QStringLiteral("id")).toString(), item.toObject());
		}

		return retVal;
	}
};


// The publication fields of an item: access level, public, read-only, removable
QString PublicationText(const QJsonObject& itemObj)
{
	return QStringLiteral("%1:%2:%3:%4").arg(
				itemObj.value(QString::fromUtf8(imtservergql::s_sharingAccessFieldId)).toString(),
				itemObj.value(QString::fromUtf8(imtservergql::s_publicFieldId)).toVariant().toString(),
				itemObj.value(QString::fromUtf8(imtservergql::s_publicReadOnlyFieldId)).toVariant().toString(),
				itemObj.value(QString::fromUtf8(imtservergql::s_publicRemovableFieldId)).toVariant().toString());
}


} // namespace


// private slots

void CCollectionListPublicationTest::OwnDocumentsKeepTheOwnerLevelTest()
{
	CFixture fixture(true);
	const QMap<QString, QJsonObject> items = fixture.GetItems();

	QCOMPARE(items.count(), 4);
	QCOMPARE(PublicationText(items.value("own-public")), QStringLiteral("Owner:true:true:false"));
	QCOMPARE(PublicationText(items.value("own-private")), QStringLiteral("Owner:false:false:false"));

	// The publications of the page are read once
	QCOMPARE(fixture.publication->readsCount, 1);
}


void CCollectionListPublicationTest::OthersGetTheLevelOfThePublicationTest()
{
	CFixture fixture(true);
	const QMap<QString, QJsonObject> items = fixture.GetItems();

	QCOMPARE(PublicationText(items.value("their-read-only")), QStringLiteral("View:true:true:false"));
	QCOMPARE(PublicationText(items.value("their-editable")), QStringLiteral("Edit:true:false:true"));
}


void CCollectionListPublicationTest::ListWithoutPublicationHasNoPublicationFieldsTest()
{
	CFixture fixture(false);
	const QMap<QString, QJsonObject> items = fixture.GetItems();

	QCOMPARE(items.count(), 4);
	for (const QJsonObject& itemObj : items){
		QVERIFY(!itemObj.contains(QString::fromUtf8(imtservergql::s_publicFieldId)));
		QVERIFY(!itemObj.contains(QString::fromUtf8(imtservergql::s_sharingAccessFieldId)));
	}
	QCOMPARE(fixture.publication->readsCount, 0);
}


I_ADD_TEST(CCollectionListPublicationTest);


