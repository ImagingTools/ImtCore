// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CSystemDocumentTransferTest.h"


// ACF includes
#include <icomp/CComponentBase.h>
#include <icomp/TSimComponentWrap.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CUserInfo.h>
#include <imtauth/IDocumentTenantTransfer.h>
#include <imtauthgql/ISpaceAccessProvider.h>
#include <imtauthgql/TenantAccess.h>
#include <imtbase/CObjectCollection.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>
#include <imtservergql/CObjectCollectionControllerCompBase.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/ImtCollection.h>


namespace
{


class CCollectionComp: public icomp::CComponentBase, public imtbase::CObjectCollection
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(CCollectionComp)
		I_REGISTER_INTERFACE(imtbase::IObjectCollection);
	I_END_COMPONENT
};


/**
	The spaces of the documents: "own-doc" of the organization A, created by carol, and "system-doc", a system document.
	A transfer moves the documents still in the source space.
*/
class CTransferComp: public icomp::CComponentBase, virtual public imtauth::IDocumentTenantTransfer
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(CTransferComp)
		I_REGISTER_INTERFACE(imtauth::IDocumentTenantTransfer);
	I_END_COMPONENT

	DocumentOwners owners;
	int transfersCount = 0;

	CTransferComp()
	{
		owners.insert(QByteArrayLiteral("own-doc"), {QByteArrayLiteral("A"), imtbase::TT_ORGANIZATION, QByteArrayLiteral("carol")});
		owners.insert(QByteArrayLiteral("system-doc"), {imtbase::s_systemTenantId.toByteArray(), imtbase::TT_SYSTEM, QByteArrayLiteral("su")});
	}

	bool GetDocumentOwners(const QByteArrayList& documentIds, DocumentOwners& documentOwners) const override
	{
		for (const QByteArray& documentId : documentIds){
			if (owners.contains(documentId)){
				documentOwners.insert(documentId, owners.value(documentId));
			}
		}

		return true;
	}

	bool GetUnboundDocuments(const QByteArrayList& /*documentIds*/, QByteArrayList& unboundIds) const override
	{
		unboundIds.clear();

		return true;
	}

	bool TransferDocuments(
				const QByteArrayList& documentIds,
				const QByteArray& sourceTenantId,
				imtbase::TenantType sourceTenantType,
				const QByteArray& targetTenantId,
				imtbase::TenantType targetTenantType,
				const imtbase::IOperationContext* /*operationContextPtr*/) override
	{
		++transfersCount;

		for (const QByteArray& documentId : documentIds){
			DocumentOwner& owner = owners[documentId];
			if (owner.tenantId == sourceTenantId && owner.tenantType == sourceTenantType){
				owner.tenantId = targetTenantId;
				owner.tenantType = targetTenantType;
			}
		}

		return true;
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


// Every user may transfer the documents of every space; the space of the system documents is never asked for
class CSpaceAccessComp: public icomp::CComponentBase, virtual public imtauthgql::ISpaceAccessProvider
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(CSpaceAccessComp)
		I_REGISTER_INTERFACE(imtauthgql::ISpaceAccessProvider);
	I_END_COMPONENT

	mutable int systemSpaceRequestsCount = 0;

	bool GetSpaceAccess(
				const imtgql::CGqlRequest& /*gqlRequest*/,
				const QByteArray& /*tenantId*/,
				imtbase::TenantType tenantType,
				SpaceAccess& access) const override
	{
		if (tenantType == imtbase::TT_SYSTEM){
			++systemSpaceRequestsCount;
		}

		access.hasAccess = true;
		access.permissions = {imtauthgql::s_transferDocumentsPermission};
		access.organizationPermissions = {imtauthgql::s_transferDocumentsPermission};

		return true;
	}
};


class CTransferControllerComp: public imtservergql::CObjectCollectionControllerCompBase
{
public:
	typedef imtservergql::CObjectCollectionControllerCompBase BaseClass;
	I_BEGIN_COMPONENT(CTransferControllerComp)
	I_END_COMPONENT

	using BaseClass::OnTransferDocuments;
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
	icomp::TSimSharedComponentPtr<CCollectionComp> collection;
	icomp::TSimSharedComponentPtr<CTransferComp> transfer;
	icomp::TSimSharedComponentPtr<CSpaceAccessComp> spaceAccess;
	icomp::TSimSharedComponentPtr<CTransferControllerComp> controller;

	CFixture()
	{
		collection->InitComponent();
		transfer->InitComponent();
		spaceAccess->InitComponent();

		controller->SetIdAttr("CollectionId", QByteArrayLiteral("Accounts"));
		controller->SetRef("ObjectCollection", collection);
		controller->SetRef("DocumentTenantTransfer", transfer);
		controller->SetRef("SpaceAccessProvider", spaceAccess);
		controller->InitComponent();
	}

	/**
		Transfer a document as the superuser outside of organizations or as carol in the organization A.
		A personal token of the user bounds its permissions.
	*/
	sdl::V1_0::imtbase::CTransferDocumentsPayload Transfer(
				bool isSuperuser,
				const QByteArray& objectId,
				const QByteArray& targetTenantId,
				const QString& targetTenantType,
				QString& errorMessage,
				bool hasPermissionBoundary = false)
	{
		sdl::V1_0::imtbase::TransferDocumentsRequestArguments arguments;
		arguments.input.Emplace();
		arguments.input->collectionId = QByteArrayLiteral("Accounts");
		arguments.input->objectIds.Emplace();
		arguments.input->objectIds->append(objectId);
		arguments.input->targetTenantId = targetTenantId;
		arguments.input->targetTenantType = targetTenantType;

		imtgql::CGqlRequest request;
		if (!sdl::V1_0::imtbase::CTransferDocumentsGqlRequest::SetupGqlRequest(request, arguments)){
			errorMessage = QStringLiteral("The request could not be made");

			return sdl::V1_0::imtbase::CTransferDocumentsPayload();
		}

		CTestUser user;
		user.SetId(isSuperuser ? QByteArrayLiteral("su") : QByteArrayLiteral("carol"));
		user.isAdmin = isSuperuser;

		imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
		contextPtr->SetUserId(user.GetId());
		contextPtr->SetTenantId(isSuperuser ? QByteArray() : QByteArrayLiteral("A"));
		contextPtr->SetUserInfo(&user);
		if (hasPermissionBoundary){
			contextPtr->SetPermissionBoundary(QByteArrayList());
		}
		request.SetGqlContext(imtgql::IGqlContextSharedPtr::CreateFromUnique(std::move(contextPtr)));

		const sdl::V1_0::imtbase::CTransferDocumentsGqlRequest transferRequest(request, false);

		return controller->OnTransferDocuments(transferRequest, request, errorMessage);
	}
};


QString GetItemStatus(const sdl::V1_0::imtbase::CTransferDocumentsPayload& payload)
{
	if (!payload.items.has_value() || payload.items->isEmpty()){
		return QString();
	}

	const sdl::V1_0::imtbase::CDocumentTransferItem& item = *payload.items->at(0);

	return item.status.value_or(QString());
}


} // namespace


// private slots

void CSystemDocumentTransferTest::SuperuserMakesSystemDocumentsTest()
{
	CFixture fixture;

	QString errorMessage;
	const sdl::V1_0::imtbase::CTransferDocumentsPayload payload = fixture.Transfer(true, QByteArrayLiteral("own-doc"), QByteArrayLiteral("any"), QStringLiteral("System"), errorMessage);

	QVERIFY2(errorMessage.isEmpty(), qPrintable(errorMessage));
	QCOMPARE(GetItemStatus(payload), QStringLiteral("Done"));
	QCOMPARE(fixture.transfer->owners.value(QByteArrayLiteral("own-doc")).tenantId, imtbase::s_systemTenantId.toByteArray());
	QCOMPARE(fixture.transfer->owners.value(QByteArrayLiteral("own-doc")).tenantType, imtbase::TT_SYSTEM);
	QCOMPARE(fixture.spaceAccess->systemSpaceRequestsCount, 0);
}


void CSystemDocumentTransferTest::MemberDoesNotMakeSystemDocumentsTest()
{
	CFixture fixture;

	QString errorMessage;
	const sdl::V1_0::imtbase::CTransferDocumentsPayload payload = fixture.Transfer(false, QByteArrayLiteral("own-doc"), QByteArrayLiteral("any"), QStringLiteral("System"), errorMessage);

	QVERIFY(errorMessage.contains(QStringLiteral("Only the superuser")));
	QCOMPARE(fixture.transfer->transfersCount, 0);
	QCOMPARE(fixture.transfer->owners.value(QByteArrayLiteral("own-doc")).tenantType, imtbase::TT_ORGANIZATION);
}


void CSystemDocumentTransferTest::SuperuserTurnsSystemDocumentsBackTest()
{
	CFixture fixture;

	QString errorMessage;
	const sdl::V1_0::imtbase::CTransferDocumentsPayload payload = fixture.Transfer(true, QByteArrayLiteral("system-doc"), QByteArrayLiteral("B"), QStringLiteral("Organization"), errorMessage);

	QVERIFY2(errorMessage.isEmpty(), qPrintable(errorMessage));
	QCOMPARE(GetItemStatus(payload), QStringLiteral("Done"));
	QCOMPARE(fixture.transfer->owners.value(QByteArrayLiteral("system-doc")).tenantId, QByteArrayLiteral("B"));
	QCOMPARE(fixture.transfer->owners.value(QByteArrayLiteral("system-doc")).tenantType, imtbase::TT_ORGANIZATION);
}


void CSystemDocumentTransferTest::MemberDoesNotMoveSystemDocumentsTest()
{
	CFixture fixture;

	QString errorMessage;
	const sdl::V1_0::imtbase::CTransferDocumentsPayload payload = fixture.Transfer(false, QByteArrayLiteral("system-doc"), QByteArrayLiteral("A"), QStringLiteral("Organization"), errorMessage);

	QCOMPARE(GetItemStatus(payload), QStringLiteral("Skipped"));
	QCOMPARE(fixture.transfer->transfersCount, 0);
	QCOMPARE(fixture.transfer->owners.value(QByteArrayLiteral("system-doc")).tenantType, imtbase::TT_SYSTEM);
}


void CSystemDocumentTransferTest::SuperuserTokenDoesNotMakeSystemDocumentsTest()
{
	CFixture fixture;

	QString errorMessage;
	fixture.Transfer(true, QByteArrayLiteral("own-doc"), QByteArrayLiteral("any"), QStringLiteral("System"), errorMessage, true);

	QVERIFY(errorMessage.contains(QStringLiteral("Only the superuser")));
	QCOMPARE(fixture.transfer->transfersCount, 0);
	QCOMPARE(fixture.transfer->owners.value(QByteArrayLiteral("own-doc")).tenantType, imtbase::TT_ORGANIZATION);
}


I_ADD_TEST(CSystemDocumentTransferTest);


