// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CSystemDocumentListTest.h"


// Qt includes
#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>

// ACF includes
#include <icomp/CComponentBase.h>
#include <icomp/TSimComponentWrap.h>
#include <iprm/TParamsPtr.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CUserInfo.h>
#include <imtauth/IDocumentTenantTransfer.h>
#include <imtauth/ITenantFilterParam.h>
#include <imtbase/CObjectCollection.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>
#include <imtservergql/CObjectCollectionControllerCompBase.h>
#include <imtservergql/DocumentSharing.h>


namespace
{


// A collection that remembers the sharing scope of the last list
class CRecordingCollectionComp: public icomp::CComponentBase, public imtbase::CObjectCollection
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(CRecordingCollectionComp)
		I_REGISTER_INTERFACE(imtbase::IObjectCollection);
	I_END_COMPONENT

	mutable bool hasTenantFilter = false;
	mutable imtauth::SharingScope sharingScope = imtauth::SS_OWN;

	imtbase::IObjectCollectionIterator* CreateObjectCollectionIterator(
				const QByteArray& objectId,
				int offset,
				int count,
				const iprm::IParamsSet* selectionParamsPtr) const override
	{
		iprm::TParamsPtr<imtauth::ITenantFilterParam> tenantFilterPtr(selectionParamsPtr, QByteArrayLiteral("TenantFilter"), false);
		hasTenantFilter = tenantFilterPtr.IsValid();
		if (tenantFilterPtr.IsValid()){
			sharingScope = tenantFilterPtr->GetSharingScope();
		}

		return imtbase::CObjectCollection::CreateObjectCollectionIterator(objectId, offset, count, selectionParamsPtr);
	}
};


// The spaces of the documents: "system-doc" is a system document, "own-doc" belongs to the organization A
class CTransferComp: public icomp::CComponentBase, virtual public imtauth::IDocumentTenantTransfer
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(CTransferComp)
		I_REGISTER_INTERFACE(imtauth::IDocumentTenantTransfer);
	I_END_COMPONENT

	bool isReadable = true;

	bool GetDocumentOwners(const QByteArrayList& documentIds, DocumentOwners& owners) const override
	{
		if (!isReadable){
			return false;
		}

		for (const QByteArray& documentId : documentIds){
			DocumentOwner owner;
			if (documentId == QByteArrayLiteral("system-doc")){
				owner.tenantId = imtbase::s_systemTenantId.toByteArray();
				owner.tenantType = imtbase::TT_SYSTEM;
			}
			else{
				owner.tenantId = QByteArrayLiteral("A");
			}

			owners.insert(documentId, owner);
		}

		return true;
	}

	bool GetUnboundDocuments(const QByteArrayList& /*documentIds*/, QByteArrayList& unboundIds) const override
	{
		unboundIds.clear();

		return true;
	}

	bool TransferDocuments(
				const QByteArrayList& /*documentIds*/,
				const QByteArray& /*sourceTenantId*/,
				imtbase::TenantType /*sourceTenantType*/,
				const QByteArray& /*targetTenantId*/,
				imtbase::TenantType /*targetTenantType*/,
				const imtbase::IOperationContext* /*operationContextPtr*/) override
	{
		return false;
	}

	bool BindDocuments(
				const QByteArrayList& /*documentIds*/,
				const QByteArray& /*targetTenantId*/,
				imtbase::TenantType /*targetTenantType*/,
				const imtbase::IOperationContext* /*operationContextPtr*/) override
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
	using BaseClass::SetupSystemDocumentInfo;
};


// A copy keeps the type, as the copy of a user component does; the type decides whether the user is the superuser
class CTestUser: public imtauth::CIdentifiableUserInfo
{
public:
	bool isAdmin = false;

	bool IsAdmin() const override
	{
		return isAdmin;
	}

	istd::IChangeableUniquePtr CloneMe(CompatibilityMode mode = CM_WITHOUT_REFS) const override
	{
		istd::TDelPtr<CTestUser> clonePtr(new CTestUser);
		if (!clonePtr->CopyFrom(*this, mode)){
			return istd::IChangeableUniquePtr();
		}

		clonePtr->isAdmin = isAdmin;

		return istd::IChangeableUniquePtr(clonePtr.PopPtr());
	}
};


struct CFixture
{
	icomp::TSimSharedComponentPtr<CRecordingCollectionComp> collection;
	icomp::TSimSharedComponentPtr<CTransferComp> transfer;
	icomp::TSimSharedComponentPtr<CListControllerComp> controller;

	explicit CFixture(bool withTransfer = true)
	{
		collection->InitComponent();
		transfer->InitComponent();

		controller->SetIdAttr("CollectionId", QByteArrayLiteral("Accounts"));
		controller->SetBoolAttr("TenantFilterEnabled", true);
		controller->SetRef("ObjectCollection", collection);
		if (withTransfer){
			controller->SetRef("DocumentTenantTransfer", transfer);
		}
		controller->InitComponent();
	}
};


/**
	The request of a user in the organization \a tenantId; the superuser outside of organizations with an empty one.
	A personal token of the user bounds its permissions.
*/
bool CreateRequest(const QByteArray& tenantId, bool isSuperuser, imtgql::CGqlRequest& request, bool hasPermissionBoundary = false)
{
	qsizetype errorPosition = -1;
	if (!request.ParseQuery(QByteArrayLiteral("{\"query\": \"query AccountsList { AccountsList(input: { }) { items { id } } }\"}"), errorPosition)){
		return false;
	}

	CTestUser user;
	user.SetId(isSuperuser ? QByteArrayLiteral("su") : QByteArrayLiteral("carol"));
	user.isAdmin = isSuperuser;

	imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
	contextPtr->SetUserId(user.GetId());
	contextPtr->SetTenantId(tenantId);
	contextPtr->SetUserInfo(&user);
	if (hasPermissionBoundary){
		contextPtr->SetPermissionBoundary(QByteArrayList());
	}
	request.SetGqlContext(imtgql::IGqlContextSharedPtr::CreateFromUnique(std::move(contextPtr)));

	return true;
}


// List items of an own document and of a system document
QJsonArray SetupItems(CFixture& fixture, const imtgql::CGqlRequest& request)
{
	QJsonArray retVal;
	retVal.append(QJsonObject());
	retVal.append(QJsonObject());

	fixture.controller->SetupSystemDocumentInfo(request, {QByteArrayLiteral("own-doc"), QByteArrayLiteral("system-doc")}, retVal);

	return retVal;
}


} // namespace


// private slots

void CSystemDocumentListTest::ListOfTransferableDocumentsSelectsAllDocumentsTest()
{
	CFixture fixture;

	imtgql::CGqlRequest request;
	QVERIFY(CreateRequest(QByteArrayLiteral("A"), false, request));

	QString errorMessage;
	fixture.controller->GetObjectListFromRequest(request, errorMessage);

	QVERIFY(fixture.collection->hasTenantFilter);
	QCOMPARE(fixture.collection->sharingScope, imtauth::SS_ALL);
}


void CSystemDocumentListTest::MemberReadsTheSystemDocumentsTest()
{
	CFixture fixture;

	imtgql::CGqlRequest request;
	QVERIFY(CreateRequest(QByteArrayLiteral("A"), false, request));

	const QJsonArray items = SetupItems(fixture, request);
	const QString systemFieldId = QString::fromUtf8(imtservergql::s_systemDocumentFieldId);
	const QString accessFieldId = QString::fromUtf8(imtservergql::s_sharingAccessFieldId);

	QCOMPARE(items[0].toObject().value(systemFieldId).toBool(true), false);
	QVERIFY(!items[0].toObject().contains(accessFieldId));

	QCOMPARE(items[1].toObject().value(systemFieldId).toBool(), true);
	QCOMPARE(items[1].toObject().value(accessFieldId).toString(), imtservergql::DocumentAccessLevelToString(imtauth::IDocumentShareInfo::DAL_VIEW));
	QCOMPARE(items[1].toObject().value(QString::fromUtf8(imtservergql::s_sharingOwnerFieldId)).toString(), QStringLiteral("System"));
}


void CSystemDocumentListTest::SuperuserChangesTheSystemDocumentsTest()
{
	CFixture fixture;

	imtgql::CGqlRequest request;
	QVERIFY(CreateRequest(QByteArray(), true, request));

	const QJsonArray items = SetupItems(fixture, request);

	QCOMPARE(
				items[1].toObject().value(QString::fromUtf8(imtservergql::s_sharingAccessFieldId)).toString(),
				imtservergql::DocumentAccessLevelToString(imtauth::IDocumentShareInfo::DAL_OWNER));
}


void CSystemDocumentListTest::CollectionWithoutTransfersMarksNothingTest()
{
	CFixture fixture(false);

	imtgql::CGqlRequest request;
	QVERIFY(CreateRequest(QByteArrayLiteral("A"), false, request));

	const QJsonArray items = SetupItems(fixture, request);

	QVERIFY(items[0].toObject().isEmpty());
	QVERIFY(items[1].toObject().isEmpty());
}


// Each document of the page may be a system document then
void CSystemDocumentListTest::UnreadableSpacesGiveTheDocumentsForReadingTest()
{
	CFixture fixture;
	fixture.transfer->isReadable = false;

	imtgql::CGqlRequest request;
	QVERIFY(CreateRequest(QByteArrayLiteral("A"), false, request));

	const QJsonArray items = SetupItems(fixture, request);

	QCOMPARE(items.size(), 2);
	for (const QJsonValue& item : items){
		QVERIFY(!item.toObject().contains(QString::fromUtf8(imtservergql::s_systemDocumentFieldId)));
		QCOMPARE(
					item.toObject().value(QString::fromUtf8(imtservergql::s_sharingAccessFieldId)).toString(),
					imtservergql::DocumentAccessLevelToString(imtauth::IDocumentShareInfo::DAL_VIEW));
	}
}


// In an organization the superuser changes the system documents in a session of its own, a personal token only reads them
void CSystemDocumentListTest::SuperuserTokenReadsTheSystemDocumentsTest()
{
	CFixture fixture;
	const QString accessFieldId = QString::fromUtf8(imtservergql::s_sharingAccessFieldId);

	imtgql::CGqlRequest sessionRequest;
	QVERIFY(CreateRequest(QByteArrayLiteral("A"), true, sessionRequest));
	QCOMPARE(
				SetupItems(fixture, sessionRequest)[1].toObject().value(accessFieldId).toString(),
				imtservergql::DocumentAccessLevelToString(imtauth::IDocumentShareInfo::DAL_OWNER));

	imtgql::CGqlRequest tokenRequest;
	QVERIFY(CreateRequest(QByteArrayLiteral("A"), true, tokenRequest, true));
	QCOMPARE(
				SetupItems(fixture, tokenRequest)[1].toObject().value(accessFieldId).toString(),
				imtservergql::DocumentAccessLevelToString(imtauth::IDocumentShareInfo::DAL_VIEW));
}


I_ADD_TEST(CSystemDocumentListTest);


