// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CSystemDocumentRemovalTest.h"


// ACF includes
#include <icomp/CComponentBase.h>
#include <icomp/TSimComponentWrap.h>
#include <ilog/CMessage.h>
#include <iprm/TParamsPtr.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CUserInfo.h>
#include <imtauth/IDocumentTenantTransfer.h>
#include <imtbase/CObjectCollection.h>
#include <imtcol/IObjectIdFilter.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>
#include <imtservergql/CObjectCollectionControllerCompBase.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/ImtCollection.h>


namespace
{


/**
	A collection that remembers what it removes and restores. The access check counts none of its documents: it selects
	active documents only, and the documents to restore are removed ones.
*/
class CRecordingCollectionComp: public icomp::CComponentBase, public imtbase::CObjectCollection
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(CRecordingCollectionComp)
		I_REGISTER_INTERFACE(imtbase::IObjectCollection);
	I_END_COMPONENT

	Ids selectedIds;
	QByteArrayList removedIds;
	QByteArrayList restoredIds;

	// The selections before the failing one succeed; none fails for -1
	int succeedingSelections = -1;
	mutable int selections = 0;

	Ids GetElementIds(int /*offset*/, int /*count*/, const iprm::IParamsSet* /*selectionParamsPtr*/, ilog::IMessageConsumer* logPtr) const override
	{
		if (succeedingSelections >= 0 && selections++ >= succeedingSelections){
			if (logPtr != nullptr){
				logPtr->AddMessage(ilog::IMessageConsumer::MessagePtr(new ilog::CMessage(istd::IInformationProvider::IC_ERROR, 0, QStringLiteral("The database is busy"), "Test")));
			}

			return Ids();
		}

		return selectedIds;
	}

	int GetElementsCount(const iprm::IParamsSet* /*selectionParamsPtr*/, ilog::IMessageConsumer* /*logPtr*/) const override
	{
		return 0;
	}

	bool RemoveElementSet(const iprm::IParamsSet* selectionParamsPtr, const imtbase::IOperationContext* /*operationContextPtr*/) override
	{
		iprm::TParamsPtr<imtcol::IObjectIdFilter> objectIdFilterPtr(selectionParamsPtr, imtcol::IObjectIdFilter::PARAM_ID, false);
		if (!objectIdFilterPtr.IsValid()){
			return false;
		}

		removedIds = objectIdFilterPtr->GetObjectIds();

		return true;
	}

	bool RestoreObjects(const Ids& objectIds, const imtbase::IOperationContext* /*operationContextPtr*/) override
	{
		restoredIds = objectIds.toList();

		return true;
	}
};


// The spaces of the documents: "system-doc" is a system document, every other one belongs to the organization A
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


class CRemovalControllerComp: public imtservergql::CObjectCollectionControllerCompBase
{
public:
	typedef imtservergql::CObjectCollectionControllerCompBase BaseClass;
	I_BEGIN_COMPONENT(CRemovalControllerComp)
	I_END_COMPONENT

	using BaseClass::OnGetDocumentAccess;
	using BaseClass::OnRemoveElementSet;
	using BaseClass::OnRestoreObjects;

	/**
		The document that the list shows and this controller does not let anybody change.
	*/
	QByteArray refusedId;

protected:
	// reimplemented (imtservergql::CObjectCollectionControllerCompBase)
	bool CheckObjectAccess(
				const imtgql::CGqlRequest& gqlRequest,
				const QByteArrayList& objectIds,
				imtauth::IDocumentShareInfo::AccessLevel accessLevel,
				QString& errorMessage) const override
	{
		if (accessLevel == imtauth::IDocumentShareInfo::DAL_OWNER && objectIds.contains(refusedId)){
			errorMessage = QStringLiteral("The document may not be changed");

			return false;
		}

		return BaseClass::CheckObjectAccess(gqlRequest, objectIds, accessLevel, errorMessage);
	}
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


// The superuser or carol in the organization \a tenantId; the superuser outside of organizations with an empty one
void SetContext(bool isSuperuser, const QByteArray& tenantId, imtgql::CGqlRequest& request)
{
	CTestUser user;
	user.SetId(isSuperuser ? QByteArrayLiteral("su") : QByteArrayLiteral("carol"));
	user.isAdmin = isSuperuser;

	imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
	contextPtr->SetUserId(user.GetId());
	contextPtr->SetTenantId(tenantId);
	contextPtr->SetUserInfo(&user);
	request.SetGqlContext(imtgql::IGqlContextSharedPtr::CreateFromUnique(std::move(contextPtr)));
}


struct CFixture
{
	icomp::TSimSharedComponentPtr<CRecordingCollectionComp> collection;
	icomp::TSimSharedComponentPtr<CTransferComp> transfer;
	icomp::TSimSharedComponentPtr<CRemovalControllerComp> controller;

	CFixture()
	{
		collection->InitComponent();
		transfer->InitComponent();

		controller->SetIdAttr("CollectionId", QByteArrayLiteral("Accounts"));
		controller->SetBoolAttr("TenantFilterEnabled", true);
		controller->SetRef("ObjectCollection", collection);
		controller->SetRef("DocumentTenantTransfer", transfer);
		controller->InitComponent();
	}

	// Remove all documents of the list as the superuser outside of organizations
	bool RemoveSet(QString& errorMessage)
	{
		sdl::V1_0::imtbase::RemoveElementSetRequestArguments arguments;
		arguments.input.Emplace();
		arguments.input->collectionId = QByteArrayLiteral("Accounts");

		imtgql::CGqlRequest request;
		if (!sdl::V1_0::imtbase::CRemoveElementSetGqlRequest::SetupGqlRequest(request, arguments)){
			errorMessage = QStringLiteral("The request could not be made");

			return false;
		}

		SetContext(true, QByteArray(), request);
		const sdl::V1_0::imtbase::CRemoveElementSetGqlRequest removeRequest(request, false);

		return controller->OnRemoveElementSet(removeRequest, request, errorMessage).success.value_or(false);
	}

	// Restore a document in the organization A
	bool Restore(bool isSuperuser, const QByteArray& objectId, QString& errorMessage)
	{
		sdl::V1_0::imtbase::RestoreObjectsRequestArguments arguments;
		arguments.input.Emplace();
		arguments.input->collectionId = QByteArrayLiteral("Accounts");
		arguments.input->objectIds.Emplace();
		arguments.input->objectIds->append(objectId);

		imtgql::CGqlRequest request;
		if (!sdl::V1_0::imtbase::CRestoreObjectsGqlRequest::SetupGqlRequest(request, arguments)){
			errorMessage = QStringLiteral("The request could not be made");

			return false;
		}

		SetContext(isSuperuser, QByteArrayLiteral("A"), request);
		const sdl::V1_0::imtbase::CRestoreObjectsGqlRequest restoreRequest(request, false);

		return controller->OnRestoreObjects(restoreRequest, request, errorMessage).success.value_or(false);
	}
};


} // namespace


// private slots

void CSystemDocumentRemovalTest::SetRemovalLeavesTheSystemDocumentsTest()
{
	CFixture fixture;
	fixture.collection->selectedIds = {QByteArrayLiteral("own-doc"), QByteArrayLiteral("system-doc"), QByteArrayLiteral("other-doc")};

	QString errorMessage;
	QVERIFY2(fixture.RemoveSet(errorMessage), qPrintable(errorMessage));
	QCOMPARE(fixture.collection->removedIds, QByteArrayList({QByteArrayLiteral("own-doc"), QByteArrayLiteral("other-doc")}));
}


void CSystemDocumentRemovalTest::SetOfSystemDocumentsIsRefusedTest()
{
	CFixture fixture;
	fixture.collection->selectedIds = {QByteArrayLiteral("system-doc")};

	QString errorMessage;
	QVERIFY(!fixture.RemoveSet(errorMessage));
	QVERIFY(errorMessage.contains(QStringLiteral("system documents only")));
	QVERIFY(fixture.collection->removedIds.isEmpty());
}


void CSystemDocumentRemovalTest::SetRemovalIsRefusedWithoutTheSpacesTest()
{
	CFixture fixture;
	fixture.collection->selectedIds = {QByteArrayLiteral("own-doc")};
	fixture.transfer->isReadable = false;

	QString errorMessage;
	QVERIFY(!fixture.RemoveSet(errorMessage));
	QVERIFY(errorMessage.contains(QStringLiteral("could not be read")));
	QVERIFY(fixture.collection->removedIds.isEmpty());
}


void CSystemDocumentRemovalTest::SetRemovalChecksTheAccessToTheObjectsTest()
{
	CFixture fixture;
	fixture.collection->selectedIds = {QByteArrayLiteral("own-doc"), QByteArrayLiteral("refused-doc")};
	fixture.controller->refusedId = QByteArrayLiteral("refused-doc");

	QString errorMessage;
	QVERIFY(!fixture.RemoveSet(errorMessage));
	QCOMPARE(errorMessage, QStringLiteral("The document may not be changed"));
	QVERIFY(fixture.collection->removedIds.isEmpty());
}


void CSystemDocumentRemovalTest::SuperuserRestoresSystemDocumentsInAnOrganizationTest()
{
	CFixture fixture;

	QString errorMessage;
	QVERIFY2(fixture.Restore(true, QByteArrayLiteral("system-doc"), errorMessage), qPrintable(errorMessage));
	QCOMPARE(fixture.collection->restoredIds, QByteArrayList({QByteArrayLiteral("system-doc")}));
}


void CSystemDocumentRemovalTest::MemberDoesNotRestoreSystemDocumentsTest()
{
	CFixture fixture;

	QString errorMessage;
	QVERIFY(!fixture.Restore(false, QByteArrayLiteral("system-doc"), errorMessage));
	QVERIFY(!errorMessage.isEmpty());
	QVERIFY(fixture.collection->restoredIds.isEmpty());
}


void CSystemDocumentRemovalTest::RestoreIsRefusedWithoutTheSpacesTest()
{
	CFixture fixture;
	fixture.transfer->isReadable = false;

	QString errorMessage;
	QVERIFY(!fixture.Restore(true, QByteArrayLiteral("system-doc"), errorMessage));
	QVERIFY(errorMessage.contains(QStringLiteral("could not be read")));
	QVERIFY(fixture.collection->restoredIds.isEmpty());
}


void CSystemDocumentRemovalTest::DocumentAccessIsRefusedWithoutTheSpacesTest()
{
	CFixture fixture;
	fixture.transfer->isReadable = false;

	sdl::V1_0::imtbase::GetDocumentAccessRequestArguments arguments;
	arguments.input.Emplace();
	arguments.input->collectionId = QByteArrayLiteral("Accounts");
	arguments.input->objectIds.Emplace();
	arguments.input->objectIds->append(QByteArrayLiteral("system-doc"));

	imtgql::CGqlRequest request;
	QVERIFY(sdl::V1_0::imtbase::CGetDocumentAccessGqlRequest::SetupGqlRequest(request, arguments));
	SetContext(true, QByteArrayLiteral("A"), request);

	const sdl::V1_0::imtbase::CGetDocumentAccessGqlRequest accessRequest(request, false);

	QString errorMessage;
	const sdl::V1_0::imtbase::CGetDocumentAccessPayload payload = fixture.controller->OnGetDocumentAccess(accessRequest, request, errorMessage);

	QVERIFY(errorMessage.contains(QStringLiteral("could not be read")));
	QVERIFY(!payload.items.has_value() || payload.items->isEmpty());
}


void CSystemDocumentRemovalTest::DocumentAccessIsRefusedWhenTheDocumentsCannotBeReadTest()
{
	auto readAccess = [](CFixture& fixture, const QByteArray& documentId, QString& errorMessage){
		sdl::V1_0::imtbase::GetDocumentAccessRequestArguments arguments;
		arguments.input.Emplace();
		arguments.input->collectionId = QByteArrayLiteral("Accounts");
		arguments.input->objectIds.Emplace();
		arguments.input->objectIds->append(documentId);

		imtgql::CGqlRequest request;
		sdl::V1_0::imtbase::CGetDocumentAccessGqlRequest::SetupGqlRequest(request, arguments);
		SetContext(false, QByteArrayLiteral("A"), request);

		return fixture.controller->OnGetDocumentAccess(sdl::V1_0::imtbase::CGetDocumentAccessGqlRequest(request, false), request, errorMessage);
	};

	// Out of reach: told as no access
	CFixture fixture;
	QString errorMessage;
	sdl::V1_0::imtbase::CGetDocumentAccessPayload payload = readAccess(fixture, QByteArrayLiteral("foreign-doc"), errorMessage);
	QVERIFY2(errorMessage.isEmpty(), qPrintable(errorMessage));
	QCOMPARE(payload.items->size(), 1);
	QCOMPARE(*payload.items->at(0)->accessLevel, QStringLiteral("None"));

	// The first or the last selection fails: an error, so the client does not close the document
	for (int succeedingSelections : {0, 1}){
		fixture.collection->succeedingSelections = succeedingSelections;
		fixture.collection->selections = 0;
		errorMessage.clear();
		payload = readAccess(fixture, QByteArrayLiteral("foreign-doc"), errorMessage);
		QVERIFY(errorMessage.contains(QStringLiteral("could not be read")));
		QVERIFY(payload.items->isEmpty());
	}

	// The count returned zero, but the verification can read the system document again.
	CFixture inconsistent;
	inconsistent.collection->selectedIds = {QByteArrayLiteral("system-doc")};
	errorMessage.clear();
	payload = readAccess(inconsistent, QByteArrayLiteral("system-doc"), errorMessage);
	QVERIFY(errorMessage.contains(QStringLiteral("could not be read")));
	QVERIFY(payload.items->isEmpty());
}


I_ADD_TEST(CSystemDocumentRemovalTest);


