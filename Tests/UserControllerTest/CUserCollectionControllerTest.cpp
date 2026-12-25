// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CUserCollectionControllerTest.h"


// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtbase/CObjectCollectionBase.h>
#include <imtauth/CUserInfo.h>
#include <imtauth/ITenantEntityBindingManager.h>
#include <imtauthgql/CAssignmentCollector.h>
#include <imtauthgql/CUserCollectionControllerComp.h>
#include <imtauthgql/CUserCollectionDocumentServiceComp.h>
#include <imtauthgql/imtauthgql.h>
#include <imtdoc/IDocumentService.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/UserCollectionDocumentService.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Users.h>


namespace
{


const QByteArray s_productId = QByteArrayLiteral("Product");
const QByteArray s_tenantId = QByteArrayLiteral("A");
const QByteArray s_userId = QByteArrayLiteral("carol");


class CTestUserControllerComp: public imtauthgql::CUserCollectionControllerComp
{
public:
	typedef imtauthgql::CUserCollectionControllerComp BaseClass;

	I_BEGIN_COMPONENT(CTestUserControllerComp);
	I_END_COMPONENT;

	using BaseClass::UpdateObjectFromRepresentationRequest;
};


class CTestUserCollectionComp:
			public icomp::CComponentBase,
			public imtbase::CObjectCollectionBase
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestUserCollectionComp);
		I_REGISTER_INTERFACE(imtbase::IObjectCollection);
		I_REGISTER_INTERFACE(imtbase::IObjectCollectionInfo);
		I_REGISTER_INTERFACE(imtbase::ICollectionInfo);
	I_END_COMPONENT;

protected:
	virtual istd::IChangeableUniquePtr CreateObjectInstance(const QByteArray& /*typeId*/) const override
	{
		return new imtauth::CIdentifiableUserInfo;
	}
};


// The roles and the groups bound to the organization A
class CTestBindingManagerComp:
			public icomp::CComponentBase,
			virtual public imtauth::ITenantEntityBindingManager
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestBindingManagerComp);
		I_REGISTER_INTERFACE(imtauth::ITenantEntityBindingManager);
	I_END_COMPONENT;

	QSet<QByteArray> m_boundIds;
	bool m_isReadable = true;

	virtual bool AddBinding(const QByteArray& /*tenantId*/, const QByteArray& /*entityType*/, const QByteArray& /*entityId*/) override { return false; }
	virtual bool RemoveBinding(const QByteArray& /*tenantId*/, const QByteArray& /*entityType*/, const QByteArray& /*entityId*/) override { return false; }
	virtual bool RemoveAllBindingsForEntity(const QByteArray& /*entityType*/, const QByteArray& /*entityId*/) override { return false; }
	virtual bool RemoveAllBindingsForTenant(const QByteArray& /*tenantId*/, const QByteArray& /*entityType*/) override { return false; }
	virtual bool HasBinding(
				const QByteArray& tenantId,
				const QByteArray& /*entityType*/,
				const QByteArray& entityId,
				bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = m_isReadable;
		}
		return m_isReadable && tenantId == s_tenantId && m_boundIds.contains(entityId);
	}
	virtual bool FindBoundEntityIds(const QByteArray& tenantId, const QByteArray& entityType, const QByteArrayList& entityIds, QSet<QByteArray>& boundIds) const override
	{
		boundIds.clear();
		for (const QByteArray& entityId : entityIds){
			bool isRead = true;
			if (tenantId.isEmpty() ? HasOrganizationBinding(entityType, entityId, &isRead) : HasBinding(tenantId, entityType, entityId, &isRead)){
				boundIds.insert(entityId);
			}
			if (!isRead){
				return false;
			}
		}

		return true;
	}

	virtual QByteArrayList GetEntityIds(const QByteArray& /*tenantId*/, const QByteArray& /*entityType*/) const override { return {}; }
	virtual QByteArrayList GetTenantIds(const QByteArray& /*entityType*/, const QByteArray& /*entityId*/) const override { return {}; }
	virtual bool HasOrganizationBinding(
				const QByteArray& /*entityType*/,
				const QByteArray& entityId,
				bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}
		return m_boundIds.contains(entityId);
	}
};


// The opened document of one user
class CTestDocumentServiceComp:
			public icomp::CComponentBase,
			virtual public imtdoc::IDocumentService
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestDocumentServiceComp);
		I_REGISTER_INTERFACE(imtdoc::IDocumentService);
	I_END_COMPONENT;

	imtauth::CIdentifiableUserInfo m_user;

	virtual QByteArray BeginDocumentTask(TaskType /*taskType*/, const TaskParams& /*params*/, Error* /*errorPtr*/ = nullptr) override { return QByteArray(); }
	virtual TaskResult WaitForTaskFinished(const QByteArray& /*taskId*/) override { return TaskResult(); }
	virtual DocumentList GetOpenedDocumentList(const QByteArray& /*workspaceId*/) const override { return {}; }
	virtual OperationStatus GetDocumentName(const QByteArray& /*workspaceId*/, const QByteArray& /*documentId*/, QString& /*documentName*/) const override { return OS_FAILED; }
	virtual OperationStatus SetDocumentName(const QByteArray& /*workspaceId*/, const QByteArray& /*documentId*/, const QString& /*documentName*/) override { return OS_FAILED; }
	virtual const istd::IChangeable* GetDocumentPtr(const QByteArray& /*workspaceId*/, const QByteArray& /*documentId*/) const override { return &m_user; }
	virtual OperationStatus GetDocumentData(const QByteArray& /*workspaceId*/, const QByteArray& /*documentId*/, istd::IChangeableSharedPtr& documentPtr) const override
	{
		documentPtr.FromUnique(m_user.CloneMe());

		return OS_OK;
	}
	virtual OperationStatus SetDocumentData(const QByteArray& /*workspaceId*/, const QByteArray& /*documentId*/, const istd::IChangeable& document) override
	{
		return m_user.CopyFrom(document) ? OS_OK : OS_FAILED;
	}
	virtual OperationStatus ExecuteDocumentMethod(const QByteArray& /*workspaceId*/, const QByteArray& /*documentId*/, const imtdoc::CDocumentMethod& /*method*/) override { return OS_FAILED; }
	virtual OperationStatus GetDocumentUndoManager(const QByteArray& /*workspaceId*/, const QByteArray& /*documentId*/, idoc::IUndoManager*& /*undoManagerPtr*/) const override { return OS_FAILED; }
	virtual OperationStatus RegisterDocumentObserver(const QByteArray& /*workspaceId*/, const QByteArray& /*documentId*/, imod::IObserver& /*observer*/) override { return OS_FAILED; }
	virtual OperationStatus UnregisterDocumentObserver(const QByteArray& /*workspaceId*/, const QByteArray& /*documentId*/, imod::IObserver& /*observer*/) override { return OS_FAILED; }
	virtual void RegisterEventHandler(imtdoc::IDocumentServiceEventHandler& /*handler*/) override {}
	virtual void UnregisterEventHandler(imtdoc::IDocumentServiceEventHandler& /*handler*/) override {}

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& /*archive*/) override { return false; }

protected:
	virtual OperationStatus AccessDocument(const QByteArray& /*workspaceId*/, const QByteArray& /*documentId*/, IDocumentAccessor& /*accessor*/) override { return OS_FAILED; }
};


class CTestUserDocumentServiceComp: public imtauthgql::CUserCollectionDocumentServiceComp
{
public:
	using imtauthgql::CUserCollectionDocumentServiceComp::OnUpdateUserFromRepresentation;
};


class CFixture
{
public:
	CFixture()
	{
		users->InitComponent();
		bindings->m_boundIds = {QByteArrayLiteral("roleA1"), QByteArrayLiteral("roleA2"), QByteArrayLiteral("groupA")};
		bindings->InitComponent();

		controller->SetIdAttr("CollectionId", "Users");
		controller->SetRef("ObjectCollection", users);
		controller->SetRef("BindingManager", bindings);
		controller->InitComponent();

		user.SetObjectUuid(s_userId);
		user.SetId(s_userId);
		user.SetName(QStringLiteral("Carol"));
	}

	/**
		UserUpdate of the user with the given roles and groups, by the superuser in \a tenantId.
	*/
	void Update(const QByteArray& tenantId, const QByteArrayList& roleIds, const QByteArrayList& groupIds)
	{
		sdl::V1_0::imtauth::CUserData userData;
		userData.productId = s_productId;
		userData.username = s_userId;
		userData.name = QStringLiteral("Carol");
		userData.roles = imtauthgql::CAssignmentCollector::CreateDirectAssignments(roleIds);
		userData.groups = imtauthgql::CAssignmentCollector::CreateDirectAssignments(groupIds);

		sdl::V1_0::imtauth::UserUpdateRequestArguments arguments;
		arguments.input.Emplace();
		arguments.input->id = s_userId;
		arguments.input->typeId = QByteArrayLiteral("User");
		arguments.input->productId = s_productId;
		arguments.input->item = userData;

		imtgql::CGqlRequest gqlRequest(imtgql::IGqlRequest::RT_MUTATION);
		QVERIFY(sdl::V1_0::imtauth::CUserUpdateGqlRequest::SetupGqlRequest(gqlRequest, arguments));

		imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
		contextPtr->SetUserId(QByteArrayLiteral("su"));
		contextPtr->SetTenantId(tenantId);
		contextPtr->SetProductId(s_productId);
		gqlRequest.SetGqlContext(imtgql::IGqlContextSharedPtr::CreateFromUnique(std::move(contextPtr)));

		const sdl::V1_0::imtauth::CUserUpdateGqlRequest updateRequest(gqlRequest, false);

		// The grants of the request are another check: only the assignments it leaves on the user are looked at here
		QString errorMessage;
		controller->UpdateObjectFromRepresentationRequest(gqlRequest, updateRequest, user, errorMessage);
	}

	const imtauth::ITenantEntityBindingManager* GetBindingManager()
	{
		return bindings.operator->();
	}

	icomp::TSimSharedComponentPtr<CTestUserCollectionComp> users;
	icomp::TSimSharedComponentPtr<CTestBindingManagerComp> bindings;
	icomp::TSimSharedComponentPtr<CTestUserControllerComp> controller;
	imtauth::CIdentifiableUserInfo user;
};


/**
	Whether the caller may store the changed account in the organization A.
*/
bool IsAccountChangeAccepted(
			const imtauth::ITenantEntityBindingManager* bindingManagerPtr,
			const QByteArray& callerId,
			const imtauth::CIdentifiableUserInfo& previous,
			const imtauth::CIdentifiableUserInfo& current)
{
	imtauth::CUserInfo caller;
	caller.SetId(callerId);

	imtgql::CGqlContext context;
	context.SetUserId(callerId);
	context.SetUserInfo(&caller);
	context.SetTenantId(s_tenantId);
	context.SetProductId(s_productId);

	QString errorMessage;
	const bool isAccepted = imtauthgql::CheckUserAccountChange(&context, bindingManagerPtr, s_userId, previous, current, errorMessage);

	return isAccepted && errorMessage.isEmpty();
}


QSet<QByteArray> ToSet(const QByteArrayList& ids)
{
	return QSet<QByteArray>(ids.cbegin(), ids.cend());
}


} // namespace


void CUserCollectionControllerTest::testUpdateInOrganization_KeepsTheRolesOutsideOfIt()
{
	CFixture fixture;
	fixture.user.SetRoles(s_productId, {QByteArrayLiteral("global"), QByteArrayLiteral("roleA1")});

	fixture.Update(s_tenantId, {QByteArrayLiteral("roleA2")}, {});

	QCOMPARE(ToSet(fixture.user.GetRoles(s_productId)), QSet<QByteArray>({QByteArrayLiteral("global"), QByteArrayLiteral("roleA2")}));
}


void CUserCollectionControllerTest::testUpdateInOrganization_KeepsTheGroupsOutsideOfIt()
{
	CFixture fixture;
	fixture.user.AddToGroup(QByteArrayLiteral("globalGroup"));
	fixture.user.AddToGroup(QByteArrayLiteral("groupA"));

	fixture.Update(s_tenantId, {}, {});

	QCOMPARE(fixture.user.GetGroups(), QByteArrayList({QByteArrayLiteral("globalGroup")}));
}


void CUserCollectionControllerTest::testUpdateWithoutRoles_KeepsTheDirectPermissions()
{
	const QByteArrayList permissions({QByteArrayLiteral("/Product/View")});

	CFixture fixture;
	fixture.user.SetRoles(s_productId, {QByteArrayLiteral("roleA1")});
	fixture.user.SetLocalPermissions(s_productId, permissions);

	fixture.Update(s_tenantId, {}, {});

	QVERIFY(fixture.user.GetRoles(s_productId).isEmpty());
	QCOMPARE(fixture.user.GetLocalPermissions(s_productId), permissions);
}


// Outside of organizations the editor shows all roles of the user: all are set
void CUserCollectionControllerTest::testUpdateInPersonalSpace_SetsAllRoles()
{
	CFixture fixture;
	fixture.user.SetRoles(s_productId, {QByteArrayLiteral("global"), QByteArrayLiteral("roleA1")});

	fixture.Update(QByteArray(), {QByteArrayLiteral("global2")}, {});

	QCOMPARE(fixture.user.GetRoles(s_productId), QByteArrayList({QByteArrayLiteral("global2")}));
}


// The account acts in all organizations: a member of A that A did not create could be taken over through a changed e-mail
// The editor outside of organizations does not show the roles and groups of the organizations: saving another change keeps them
void CUserCollectionControllerTest::testSavedDocumentOutsideOfOrganizations_KeepsTheAssignmentsOfOrganizations()
{
	namespace sdlauth = sdl::V1_0::imtauth;

	icomp::TSimSharedComponentPtr<CTestBindingManagerComp> bindings;
	bindings->m_boundIds = {QByteArrayLiteral("roleA1"), QByteArrayLiteral("groupA")};
	bindings->InitComponent();

	icomp::TSimSharedComponentPtr<CTestDocumentServiceComp> documents;
	documents->m_user.SetObjectUuid(s_userId);
	documents->m_user.SetId(s_userId);
	documents->m_user.SetRoles(s_productId, {QByteArrayLiteral("global"), QByteArrayLiteral("roleA1")});
	documents->m_user.AddToGroup(QByteArrayLiteral("globalGroup"));
	documents->m_user.AddToGroup(QByteArrayLiteral("groupA"));
	documents->InitComponent();

	icomp::TSimSharedComponentPtr<CTestUserDocumentServiceComp> service;
	service->SetRef("CollectionDocumentService", documents);
	service->SetRef("BindingManager", bindings);
	service->InitComponent();

	imtauth::CUserInfo superuser;
	superuser.SetId(QByteArrayLiteral("su"));

	imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
	contextPtr->SetUserId(QByteArrayLiteral("su"));
	contextPtr->SetUserInfo(&superuser);
	contextPtr->SetProductId(s_productId);
	const imtgql::IGqlContextSharedPtr sharedContextPtr = imtgql::IGqlContextSharedPtr::CreateFromUnique(std::move(contextPtr));

	// The shown role stays, the shown group is taken away
	sdlauth::CUserData userData;
	userData.productId = s_productId;
	userData.username = s_userId;
	userData.roles = imtauthgql::CAssignmentCollector::CreateDirectAssignments({QByteArrayLiteral("global")});
	userData.groups = imtauthgql::CAssignmentCollector::CreateDirectAssignments({});

	sdlauth::UpdateUserFromRepresentationRequestArguments writeArguments;
	writeArguments.input.Emplace();
	writeArguments.input->documentId = s_userId;
	writeArguments.input->user = userData;
	imtgql::CGqlRequest writeRequest(imtgql::IGqlRequest::RT_MUTATION);
	QVERIFY(sdlauth::CUpdateUserFromRepresentationGqlRequest::SetupGqlRequest(writeRequest, writeArguments));
	writeRequest.SetGqlContext(sharedContextPtr);

	QString errorMessage;
	service->OnUpdateUserFromRepresentation(sdlauth::CUpdateUserFromRepresentationGqlRequest(writeRequest, false), writeRequest, errorMessage);
	QVERIFY2(errorMessage.isEmpty(), qPrintable(errorMessage));

	QCOMPARE(ToSet(documents->m_user.GetRoles(s_productId)), QSet<QByteArray>({QByteArrayLiteral("global"), QByteArrayLiteral("roleA1")}));
	QCOMPARE(documents->m_user.GetGroups(), QByteArrayList({QByteArrayLiteral("groupA")}));
}


void CUserCollectionControllerTest::testAccountChangeInOrganization_data()
{
	QTest::addColumn<QString>("field");

	QTest::newRow("name") << QStringLiteral("name");
	QTest::newRow("login") << QStringLiteral("login");
	QTest::newRow("e-mail") << QStringLiteral("e-mail");
	QTest::newRow("password") << QStringLiteral("password");
	QTest::newRow("state") << QStringLiteral("state");
	QTest::newRow("sign-in") << QStringLiteral("sign-in");
}


void CUserCollectionControllerTest::testAccountChangeInOrganization()
{
	QFETCH(QString, field);

	CFixture fixture;
	imtauth::CIdentifiableUserInfo changedUser;
	QVERIFY(changedUser.CopyFrom(fixture.user));
	if (field == QStringLiteral("name")){
		changedUser.SetName(QStringLiteral("Other"));
	}
	else if (field == QStringLiteral("login")){
		changedUser.SetId(QByteArrayLiteral("other"));
	}
	else if (field == QStringLiteral("e-mail")){
		changedUser.SetMail(QStringLiteral("other@example.test"));
	}
	else if (field == QStringLiteral("password")){
		changedUser.SetPasswordHash(QByteArrayLiteral("hash"));
	}
	else if (field == QStringLiteral("state")){
		changedUser.SetEnabled(!fixture.user.IsEnabled());
	}
	else{
		imtauth::IUserInfo::SystemInfo systemInfo;
		systemInfo.systemId = QByteArrayLiteral("Ldap");
		systemInfo.enabled = true;
		QVERIFY(changedUser.AddToSystem(systemInfo));
	}

	const QByteArray administratorId = QByteArrayLiteral("administrator");
	QVERIFY(!IsAccountChangeAccepted(fixture.GetBindingManager(), administratorId, fixture.user, changedUser));
	QVERIFY(IsAccountChangeAccepted(fixture.GetBindingManager(), s_userId, fixture.user, changedUser));

	fixture.bindings->m_boundIds.insert(s_userId);
	QVERIFY(IsAccountChangeAccepted(fixture.GetBindingManager(), administratorId, fixture.user, changedUser));

	fixture.bindings->m_isReadable = false;
	QVERIFY(!IsAccountChangeAccepted(fixture.GetBindingManager(), administratorId, fixture.user, changedUser));
}


void CUserCollectionControllerTest::testAccountChangeInOrganization_AcceptsRolesOfEveryUser()
{
	CFixture fixture;
	imtauth::CIdentifiableUserInfo changedUser;
	QVERIFY(changedUser.CopyFrom(fixture.user));
	changedUser.SetRoles(s_productId, {QByteArrayLiteral("roleA1")});
	changedUser.AddToGroup(QByteArrayLiteral("groupA"));

	// An editor writes the system of the password sign-in explicitly
	QVERIFY(changedUser.AddToSystem(imtauth::IUserInfo::SystemInfo()));

	QVERIFY(IsAccountChangeAccepted(fixture.GetBindingManager(), QByteArrayLiteral("administrator"), fixture.user, changedUser));
}


void CUserCollectionControllerTest::testAccountChangeInOrganization_RefusesWithoutBindings()
{
	CFixture fixture;
	imtauth::CIdentifiableUserInfo changedUser;
	QVERIFY(changedUser.CopyFrom(fixture.user));
	changedUser.SetName(QStringLiteral("Other"));

	QVERIFY(!IsAccountChangeAccepted(nullptr, QByteArrayLiteral("administrator"), fixture.user, changedUser));
}


I_ADD_TEST(CUserCollectionControllerTest);


