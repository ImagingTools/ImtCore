// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CCollectionDocumentServiceAccessTest.h"


// ACF includes
#include <icomp/CComponentBase.h>
#include <icomp/TSimComponentWrap.h>
#include <iprm/TParamsPtr.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CUserInfo.h>
#include <imtauth/ITenantFilterParam.h>
#include <imtbase/CObjectCollection.h>
#include <imtcol/IObjectIdFilter.h>
#include <imtdoc/CDocumentServiceBase.h>
#include <imtdoc/imtdoc.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>
#include <imtservergql/CCollectionDocumentServiceControllerComp.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/CollectionDocumentService.h>


namespace
{


namespace CDM = sdl::V1_0::imtbase;


const QByteArray s_userId = QByteArrayLiteral("carol");


/// The documents of the organizations and of the personal spaces, selected as the database does it: by their owner and ID
class COwnedCollectionComp: public icomp::CComponentBase, public imtbase::CObjectCollection
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(COwnedCollectionComp)
		I_REGISTER_INTERFACE(imtbase::IObjectCollection);
	I_END_COMPONENT

	QMap<QByteArray, QByteArray> m_owners = {{"of-a", "A"}, {"of-b", "B"}, {"of-carol", s_userId}, {"of-dora", "dora"}};

	int GetElementsCount(const iprm::IParamsSet* selectionParamsPtr, ilog::IMessageConsumer* /*logPtr*/) const override
	{
		iprm::TParamsPtr<imtauth::ITenantFilterParam> tenantFilterPtr(selectionParamsPtr, QByteArrayLiteral("TenantFilter"), false);
		iprm::TParamsPtr<imtcol::IObjectIdFilter> objectIdFilterPtr(selectionParamsPtr, imtcol::IObjectIdFilter::PARAM_ID, false);
		if (!tenantFilterPtr.IsValid() || !objectIdFilterPtr.IsValid()){
			return m_owners.size();
		}

		int retVal = 0;
		for (const QByteArray& documentId : objectIdFilterPtr->GetObjectIds()){
			retVal += (m_owners.contains(documentId) && m_owners.value(documentId) == tenantFilterPtr->GetTenantId()) ? 1 : 0;
		}

		return retVal;
	}
};


/// A service with the documents opened before; remembers the tasks that reached it
class CDocumentServiceComp: public icomp::CComponentBase, public imtdoc::CDocumentServiceBase
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CDocumentServiceComp)
		I_REGISTER_INTERFACE(imtdoc::IDocumentService)
	I_END_COMPONENT;

	QList<TaskType> m_tasks;
	/// The object the document "document" is opened from; empty for a new one
	QByteArray m_openedObjectId;

	QByteArray BeginDocumentTask(TaskType taskType, const TaskParams& /*params*/, Error* /*errorPtr*/) override
	{
		m_tasks.append(taskType);

		return QByteArrayLiteral("task");
	}

	TaskResult WaitForTaskFinished(const QByteArray& /*taskId*/) override
	{
		TaskResult retVal;
		retVal.documentId = QByteArrayLiteral("document");

		return retVal;
	}

	DocumentList GetOpenedDocumentList(const QByteArray& /*workspaceId*/) const override
	{
		DocumentListItem item;
		item.documentId = QByteArrayLiteral("document");
		item.documentSourceRef = m_openedObjectId.isEmpty() ? QByteArray() : imtdoc::ObjectIdToSourceRef(m_openedObjectId);

		return {item};
	}

protected:
	istd::IChangeableUniquePtr CreateObject(const QByteArray& /*typeId*/) const override { return nullptr; }
	idoc::IUndoManagerUniquePtr CreateUndoManager() const override { return nullptr; }
	bool OnDocumentCreated(
				const QByteArray& /*typeId*/,
				const iprm::IParamsSet* /*initParams*/,
				istd::IChangeable& /*document*/,
				QString& /*errorMessage*/) override
	{
		return false;
	}
};


class CControllerComp: public imtservergql::CCollectionDocumentServiceControllerComp
{
public:
	using imtservergql::CCollectionDocumentServiceControllerComp::OnOpenDocument;
	using imtservergql::CCollectionDocumentServiceControllerComp::OnSaveDocument;
};


class CFixture
{
public:
	explicit CFixture(bool hasCollection = true, bool isOrganizationChecked = true)
	{
		collection->InitComponent();
		service->InitComponent();
		m_user.SetId(s_userId);

		controller->SetIdAttr("CollectionId", QByteArrayLiteral("Roles"));
		controller->SetRef("CollectionDocumentService", service);
		if (hasCollection){
			controller->SetRef("ObjectCollection", collection);
		}
		if (!isOrganizationChecked){
			controller->SetBoolAttr("IsOrganizationChecked", false);
		}
		controller->InitComponent();
	}

	/// The error of the request of Carol in the organization; in her personal space for an empty one
	QString Open(const QByteArray& tenantId, const QByteArray& objectId)
	{
		CDM::CObjectId input;
		input.id = objectId;
		input.collectionId = QByteArrayLiteral("Roles");

		imtgql::CGqlRequest request;
		SetupRequest(request, CDM::COpenDocumentGqlRequest::GetCommandId(), input, tenantId);

		QString errorMessage;
		const CDM::CDocumentInfo info = controller->OnOpenDocument(CDM::COpenDocumentGqlRequest(request, false), request, errorMessage);

		return errorMessage.isEmpty() && !info.documentId ? QStringLiteral("<no document>") : errorMessage;
	}

	QString Save(const QByteArray& tenantId, const QByteArray& openedObjectId)
	{
		service->m_openedObjectId = openedObjectId;

		CDM::CSaveDocumentInput input;
		input.documentId = QByteArrayLiteral("document");
		input.collectionId = QByteArrayLiteral("Roles");
		input.documentName = QStringLiteral("Role");

		imtgql::CGqlRequest request;
		SetupRequest(request, CDM::CSaveDocumentGqlRequest::GetCommandId(), input, tenantId);

		QString errorMessage;
		controller->OnSaveDocument(CDM::CSaveDocumentGqlRequest(request, false), request, errorMessage);

		return errorMessage;
	}

	icomp::TSimSharedComponentPtr<COwnedCollectionComp> collection;
	icomp::TSimSharedComponentPtr<CDocumentServiceComp> service;
	icomp::TSimSharedComponentPtr<CControllerComp> controller;

private:
	template <typename Input>
	void SetupRequest(imtgql::CGqlRequest& request, const QByteArray& commandId, const Input& input, const QByteArray& tenantId)
	{
		imtgql::CGqlParamObject inputObject;
		QVERIFY(input.WriteToGraphQlObject(inputObject));

		request.SetCommandId(commandId);
		request.AddParam("input", inputObject);

		imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
		contextPtr->SetUserInfo(&m_user);
		contextPtr->SetUserId(s_userId);
		contextPtr->SetTenantId(tenantId);
		request.SetGqlContext(imtgql::IGqlContextSharedPtr::CreateFromUnique(std::move(contextPtr)));
	}

	imtauth::CUserInfo m_user;
};


void AddSpaces()
{
	QTest::addColumn<QByteArray>("tenantId");
	QTest::addColumn<QByteArray>("objectId");
	QTest::addColumn<bool>("isAllowed");

	QTest::newRow("own organization") << QByteArrayLiteral("A") << QByteArrayLiteral("of-a") << true;
	QTest::newRow("foreign organization") << QByteArrayLiteral("A") << QByteArrayLiteral("of-b") << false;
	QTest::newRow("own space from an organization") << QByteArrayLiteral("A") << QByteArrayLiteral("of-carol") << false;
	QTest::newRow("own space") << QByteArray() << QByteArrayLiteral("of-carol") << true;
	QTest::newRow("organization from the own space") << QByteArray() << QByteArrayLiteral("of-a") << false;
	QTest::newRow("foreign space") << QByteArray() << QByteArrayLiteral("of-dora") << false;
}


} // anonymous namespace


void CCollectionDocumentServiceAccessTest::testOpen_data()
{
	AddSpaces();
}


void CCollectionDocumentServiceAccessTest::testOpen()
{
	QFETCH(QByteArray, tenantId);
	QFETCH(QByteArray, objectId);
	QFETCH(bool, isAllowed);

	CFixture fixture;
	QCOMPARE(fixture.Open(tenantId, objectId), isAllowed ? QString() : QStringLiteral("Document does not exist"));
	QCOMPARE(fixture.service->m_tasks.size(), isAllowed ? 1 : 0);
}


void CCollectionDocumentServiceAccessTest::testSave_data()
{
	AddSpaces();
}


void CCollectionDocumentServiceAccessTest::testSave()
{
	QFETCH(QByteArray, tenantId);
	QFETCH(QByteArray, objectId);
	QFETCH(bool, isAllowed);

	CFixture fixture;
	// A document the space may not even view is answered like a removed one
	QCOMPARE(fixture.Save(tenantId, objectId), isAllowed
				? QString()
				: QStringLiteral("The document was removed or is no longer available to you. Copy the changes you need and close it."));
	QCOMPARE(fixture.service->m_tasks.size(), isAllowed ? 1 : 0);
}


void CCollectionDocumentServiceAccessTest::testWithoutCollection_Refuses()
{
	const QString refusal = QStringLiteral("The access to the documents cannot be checked");

	CFixture fixture(false);
	QCOMPARE(fixture.Open("A", "of-b"), refusal);
	QCOMPARE(fixture.Open("A", "of-a"), refusal);
	QCOMPARE(fixture.Save("A", "of-b"), refusal);
	QVERIFY(fixture.service->m_tasks.isEmpty());
}


void CCollectionDocumentServiceAccessTest::testOrganizationNotChecked_LeavesItToTheHandler()
{
	// A ticket belongs to its reporter and assignees, whatever organization they work in
	CFixture fixture(true, false);
	QCOMPARE(fixture.Open("A", "of-b"), QString());
	QCOMPARE(fixture.Save("A", "of-b"), QString());
	QCOMPARE(fixture.service->m_tasks.size(), 2);
}


void CCollectionDocumentServiceAccessTest::testNewDocument_IsSaved()
{
	// It belongs to nobody yet: the save binds it to the organization of the request
	CFixture fixture;
	QCOMPARE(fixture.Save("A", QByteArray()), QString());
	QCOMPARE(fixture.service->m_tasks.size(), 1);
}


I_ADD_TEST(CCollectionDocumentServiceAccessTest);


