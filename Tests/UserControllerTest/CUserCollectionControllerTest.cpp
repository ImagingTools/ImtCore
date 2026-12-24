// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CUserCollectionControllerTest.h"


// ACF includes
#include <icomp/TMakeComponentWrap.h>
#include <icomp/TSimComponentWrap.h>
#include <icomp/TSimComponentsFactory.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtbase/CCollectionInfo.h>
#include <imtbase/CObjectCollectionBase.h>
#include <imtcrypt/CMD5HashCalculator.h>
#include <imtauth/CRole.h>
#include <imtauth/CTenantInfoComp.h>
#include <imtauth/CTenantManagerComp.h>
#include <imtauth/CUserGroupInfo.h>
#include <imtauth/CUserInfo.h>
#include <imtauth/CUserInfoComp.h>
#include <imtauth/IRoleInfoProvider.h>
#include <imtauth/ITenantEntityBindingManager.h>
#include <imtauth/ITenantMembershipManager.h>
#include <imtauth/IUserGroupInfoProvider.h>
#include <imtauthgql/CAssignmentCollector.h>
#include <imtauthgql/CUserCollectionControllerComp.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Users.h>


namespace
{


const QByteArray s_productId = QByteArrayLiteral("Product");
const QByteArray s_otherProductId = QByteArrayLiteral("OtherProduct");
const QByteArray s_tenantId = QByteArrayLiteral("11111111-1111-4111-8111-111111111111");
const QByteArray s_userId = QByteArrayLiteral("carol");


class CTestUserControllerComp: public imtauthgql::CUserCollectionControllerComp
{
public:
	typedef imtauthgql::CUserCollectionControllerComp BaseClass;

	I_BEGIN_COMPONENT(CTestUserControllerComp);
	I_END_COMPONENT;

	using BaseClass::InsertObject;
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

	// The next user is refused, as a storage does whose rows are unique; with a login another request stores a user first
	bool isNextRefused = false;
	QByteArray rivalLogin;

	// reimplemented (imtbase::IObjectCollection)
	virtual Id InsertNewObject(
				const QByteArray& typeId,
				const QString& name,
				const QString& description,
				const istd::IChangeable* defaultValuePtr = nullptr,
				const Id& proposedElementId = Id(),
				const idoc::IDocumentMetaInfo* dataMetaInfoPtr = nullptr,
				const idoc::IDocumentMetaInfo* elementMetaInfoPtr = nullptr,
				const imtbase::IOperationContext* operationContextPtr = nullptr) override
	{
		if (!isNextRefused){
			return imtbase::CObjectCollectionBase::InsertNewObject(typeId, name, description, defaultValuePtr, proposedElementId, dataMetaInfoPtr, elementMetaInfoPtr, operationContextPtr);
		}

		isNextRefused = false;
		if (!rivalLogin.isEmpty()){
			imtauth::CIdentifiableUserInfo rival;
			rival.SetObjectUuid(QByteArrayLiteral("rival"));
			rival.SetId(rivalLogin);
			imtbase::CObjectCollectionBase::InsertNewObject(typeId, name, description, &rival, QByteArrayLiteral("rival"));
		}

		return Id();
	}

protected:
	virtual istd::IChangeableUniquePtr CreateObjectInstance(const QByteArray& typeId) const override
	{
		if (typeId == QByteArrayLiteral("Tenant")){
			return new imtauth::CIdentifiableTenantInfo;
		}
		if (typeId == QByteArrayLiteral("Role")){
			return new imtauth::CIdentifiableRoleInfo;
		}
		if (typeId == QByteArrayLiteral("Group")){
			return new imtauth::CIdentifiableUserGroupInfo;
		}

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
			*isReadPtr = true;
		}
		return tenantId == s_tenantId && m_boundIds.contains(entityId);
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


// Keeps what is added: the users that became members of an organization
class CTestMembershipManagerComp:
			public icomp::CComponentBase,
			virtual public imtauth::ITenantMembershipManager
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestMembershipManagerComp);
		I_REGISTER_INTERFACE(imtauth::ITenantMembershipManager);
	I_END_COMPONENT;

	QSet<QPair<QByteArray, QByteArray>> m_members;

	virtual MembershipIds GetMembershipsByTenant(const QByteArray& /*tenantId*/, bool* /*isReadPtr*/) const override { return {}; }
	virtual MembershipIds GetMembershipsByUser(const QByteArray& /*userId*/, bool* /*isReadPtr*/) const override { return {}; }
	virtual imtauth::ITenantMembershipUniquePtr GetMembership(const QByteArray& /*membershipId*/) const override { return {}; }
	virtual imtauth::ITenantMembershipUniquePtr FindMembership(
				const QByteArray& /*userId*/,
				const QByteArray& /*tenantId*/,
				bool* /*isReadPtr*/) const override
	{
		return {};
	}
	virtual QByteArray AddMembership(const QByteArray& userId, const QByteArray& tenantId) override
	{
		m_members.insert({userId, tenantId});

		return QByteArrayLiteral("membership");
	}
	virtual bool RemoveMembership(const QByteArray& /*membershipId*/) override { return false; }
	virtual bool UpdateMembershipOrganizationPermissions(const QByteArray& /*membershipId*/, const QByteArrayList& /*permissions*/) override { return false; }
	virtual bool IsMember(const QByteArray& userId, const QByteArray& tenantId) const override
	{
		return m_members.contains({userId, tenantId});
	}
};


// The role "reader" allows /Read, the role "writer" allows /Write
class CTestRoleProviderComp:
			public icomp::CComponentBase,
			virtual public imtauth::IRoleInfoProvider
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestRoleProviderComp);
		I_REGISTER_INTERFACE(imtauth::IRoleInfoProvider);
	I_END_COMPONENT;

	virtual const imtbase::ICollectionInfo& GetRoleList() const override { return m_roleList; }
	virtual imtauth::IRoleUniquePtr GetRole(const QByteArray& roleId, const iprm::IParamsSet* /*paramsPtr*/) const override
	{
		const QHash<QByteArray, QByteArray> permissions = {
			{QByteArrayLiteral("reader"), QByteArrayLiteral("/Read")},
			{QByteArrayLiteral("writer"), QByteArrayLiteral("/Write")}
		};
		if (!permissions.contains(roleId)){
			return imtauth::IRoleUniquePtr();
		}

		imtauth::IRoleUniquePtr rolePtr(new imtauth::CIdentifiableRoleInfo);
		rolePtr->SetRoleId(roleId);
		rolePtr->SetProductId(s_productId);
		rolePtr->SetLocalPermissions({permissions.value(roleId)});

		return rolePtr;
	}

private:
	imtbase::CCollectionInfo m_roleList;
};


class CTestGroupProviderComp:
			public CTestUserCollectionComp,
			virtual public imtauth::IUserGroupInfoProvider
{
public:
	typedef CTestUserCollectionComp BaseClass;

	I_BEGIN_COMPONENT(CTestGroupProviderComp);
		I_REGISTER_INTERFACE(imtauth::IUserGroupInfoProvider);
	I_END_COMPONENT;

	virtual const imtbase::ICollectionInfo& GetUserGroupList() const override { return *this; }
	virtual imtauth::IUserGroupInfoSharedPtr GetUserGroup(const QByteArray& groupId, const iprm::IParamsSet* /*paramsPtr*/) const override
	{
		imtbase::IObjectCollection::DataPtr dataPtr;
		imtauth::IUserGroupInfoSharedPtr groupPtr;
		if (GetObjectData(groupId, dataPtr)){
			groupPtr.SetCastedPtr(dataPtr);
		}

		return groupPtr;
	}

	void AddGroup(
				const QByteArray& groupId,
				const QByteArray& productId,
				const QByteArrayList& permissions,
				const QByteArray& parentGroupId = QByteArray())
	{
		imtauth::CIdentifiableUserGroupInfo group;
		group.SetObjectUuid(groupId);
		if (!productId.isEmpty()){
			group.SetLocalPermissions(productId, permissions);
		}
		if (!parentGroupId.isEmpty()){
			group.AddParentGroup(parentGroupId);
		}

		InsertNewObject("Group", QString::fromUtf8(groupId), QString(), &group, groupId);
	}
};


typedef icomp::TMakeComponentWrap<imtcrypt::CMD5HashCalculator, imtcrypt::IHashGenerator> CHashCalculatorComp;


class CAdminUserInfo: public imtauth::CIdentifiableUserInfo
{
public:
	virtual bool IsAdmin() const override
	{
		return true;
	}

	virtual istd::IChangeableUniquePtr CloneMe(CompatibilityMode /*mode*/) const override
	{
		return new CAdminUserInfo;
	}
};


class CFixture
{
public:
	CFixture()
	{
		users->InitComponent();
		roleCollection->InitComponent();
		tenants->InitComponent();
		tenantManager->SetRef("TenantCollection", tenants);
		tenantManager->SetFactory("TenantFactory", &tenantFactory);
		tenantManager->InitComponent();
		bindings->m_boundIds = {QByteArrayLiteral("roleA1"), QByteArrayLiteral("roleA2"), QByteArrayLiteral("groupA")};
		bindings->InitComponent();
		memberships->InitComponent();
		roles->InitComponent();
		groups->InitComponent();
		hashCalculator->InitComponent();
		userFactory->SetRef("RoleProvider", roles);

		controller->SetIdAttr("CollectionId", "Users");
		controller->SetRef("ObjectCollection", users);
		controller->SetRef("RoleCollection", roleCollection);
		controller->SetRef("UserGroupCollection", groups);
		controller->SetRef("TenantManager", tenantManager);
		controller->SetRef("BindingManager", bindings);
		controller->SetRef("MembershipManager", memberships);
		controller->SetRef("RoleInfoProvider", roles);
		controller->SetRef("UserGroupInfoProvider", groups);
		controller->SetRef("HashCalculator", hashCalculator);
		controller->SetFactory("UserFactory", &userFactory);
		controller->InitComponent();

		user.SetObjectUuid(s_userId);
		user.SetId(s_userId);
		user.SetName(QStringLiteral("Carol"));
	}

	// Anna created the organization. In the other product only the role of the organization gives her /Read.
	// /Write is a personal grant, present in both the stored user and the request user.
	void PrepareOtherProduct()
	{
		imtauth::CIdentifiableTenantInfo tenant;
		tenant.SetTenantId(s_tenantId);
		tenant.SetCreatorId("anna");
		tenant.SetOwnerId("owner");
		tenant.SetActive(true);
		tenant.SetTenantPermissions({"/Read", "/Write"});
		QCOMPARE(tenants->InsertNewObject("Tenant", QStringLiteral("A"), QString(), &tenant, s_tenantId), s_tenantId);

		const QByteArray roleId = QByteArrayLiteral("otherReader");
		imtauth::CIdentifiableRoleInfo role;
		role.SetObjectUuid(roleId);
		role.SetRoleId(roleId);
		role.SetProductId(s_otherProductId);
		role.SetLocalPermissions({"/Read"});
		QCOMPARE(roleCollection->InsertNewObject("Role", QStringLiteral("Reader"), QString(), &role, roleId), roleId);
		bindings->m_boundIds.insert(roleId);

		const QByteArray callerId = QByteArrayLiteral("anna");
		imtauth::CIdentifiableUserInfo storedCaller;
		storedCaller.SetObjectUuid(callerId);
		storedCaller.SetId(callerId);
		storedCaller.SetRoles(s_otherProductId, {roleId});
		storedCaller.SetLocalPermissions(s_otherProductId, {"/Write"});
		QCOMPARE(users->InsertNewObject("User", QStringLiteral("Anna"), QString(), &storedCaller, callerId), callerId);
	}

	/**
		UserUpdate of the user with the given roles and groups in \a tenantId.
		\param callerPtr	[optional] The superuser, or a user without permissions when it is not given.
		\return The error, empty when the update was accepted.
	*/
	QString Update(
				const QByteArray& tenantId,
				const QByteArrayList& roleIds,
				const QByteArrayList& groupIds,
				const imtauth::IUserInfo* callerPtr = nullptr)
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
		if (!sdl::V1_0::imtauth::CUserUpdateGqlRequest::SetupGqlRequest(gqlRequest, arguments)){
			return QStringLiteral("The request could not be made");
		}

		imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
		contextPtr->SetUserId(QByteArrayLiteral("caller"));
		contextPtr->SetUserInfo(callerPtr);
		contextPtr->SetTenantId(tenantId);
		contextPtr->SetProductId(s_productId);
		gqlRequest.SetGqlContext(imtgql::IGqlContextSharedPtr::CreateFromUnique(std::move(contextPtr)));

		const sdl::V1_0::imtauth::CUserUpdateGqlRequest updateRequest(gqlRequest, false);

		QString errorMessage;
		const bool isAccepted = controller->UpdateObjectFromRepresentationRequest(gqlRequest, updateRequest, user, errorMessage);
		if (!isAccepted && errorMessage.isEmpty()){
			return QStringLiteral("The update was refused and no error was given");
		}

		return errorMessage;
	}

	/**
		UserAdd in organization A. Only the current product is resolved in the request user.
		\param tenantPermissions	The scope of the organization.
		\return The error, empty when the user was created.
	*/
	QString Add(
				const std::optional<bool>& membership,
				const std::optional<bool>& mustChangePassword,
				const QByteArrayList& roleIds = {},
				const QByteArrayList& groupIds = {},
				const QByteArrayList& tenantPermissions = {QByteArrayLiteral("/Read"), QByteArrayLiteral("/Write")})
	{
		sdl::V1_0::imtauth::CUserData userData;
		userData.id = s_userId;
		userData.productId = s_productId;
		userData.username = s_userId;
		userData.name = QStringLiteral("Carol");
		userData.password = QStringLiteral("first password");
		userData.roles = imtauthgql::CAssignmentCollector::CreateDirectAssignments(roleIds);
		userData.groups = imtauthgql::CAssignmentCollector::CreateDirectAssignments(groupIds);

		sdl::V1_0::imtauth::UserAddRequestArguments arguments;
		arguments.input.Emplace();
		arguments.input->id = s_userId;
		arguments.input->typeId = QByteArrayLiteral("User");
		arguments.input->productId = s_productId;
		arguments.input->item = userData;
		if (membership.has_value()){
			arguments.input->membership = *membership;
		}
		if (mustChangePassword.has_value()){
			arguments.input->mustChangePassword = *mustChangePassword;
		}

		imtgql::CGqlRequest gqlRequest(imtgql::IGqlRequest::RT_MUTATION);
		if (!sdl::V1_0::imtauth::CUserAddGqlRequest::SetupGqlRequest(gqlRequest, arguments)){
			return QStringLiteral("The request could not be made");
		}

		imtauth::CIdentifiableUserInfo caller;
		caller.SetId(QByteArrayLiteral("anna"));
		caller.SetLocalPermissions(s_productId, {QByteArrayLiteral("/Read"), QByteArrayLiteral("/Write")});
		caller.SetLocalPermissions(s_otherProductId, {QByteArrayLiteral("/Write")});

		imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
		contextPtr->SetUserId(QByteArrayLiteral("anna"));
		contextPtr->SetUserInfo(&caller);
		contextPtr->SetTenantId(s_tenantId);
		contextPtr->SetTenantPermissions(tenantPermissions);
		contextPtr->SetProductId(s_productId);
		if (hasTokenBoundary){
			contextPtr->SetPermissionBoundary({QByteArrayLiteral("/Read")});
		}
		gqlRequest.SetGqlContext(imtgql::IGqlContextSharedPtr::CreateFromUnique(std::move(contextPtr)));

		QString errorMessage;
		const QJsonObject result = controller->InsertObject(gqlRequest, errorMessage);
		if (result.isEmpty() && errorMessage.isEmpty()){
			return QStringLiteral("The user was not created and no error was given");
		}

		return errorMessage;
	}

	/**
		The created user as it is stored, null when there is none.
	*/
	const imtauth::IUserInfo* GetStoredUser()
	{
		storedUserPtr.Reset();
		if (!users->GetObjectData(s_userId, storedUserPtr)){
			return nullptr;
		}

		return dynamic_cast<const imtauth::IUserInfo*>(storedUserPtr.GetPtr());
	}

	bool hasTokenBoundary = false;
	icomp::TSimSharedComponentPtr<CTestUserCollectionComp> users;
	icomp::TSimSharedComponentPtr<CTestUserCollectionComp> roleCollection;
	icomp::TSimSharedComponentPtr<CTestUserCollectionComp> tenants;
	icomp::TSimComponentsFactory<imtauth::CTenantInfoComp> tenantFactory;
	icomp::TSimSharedComponentPtr<imtauth::CTenantManagerComp> tenantManager;
	icomp::TSimSharedComponentPtr<CTestBindingManagerComp> bindings;
	icomp::TSimSharedComponentPtr<CTestMembershipManagerComp> memberships;
	icomp::TSimSharedComponentPtr<CTestRoleProviderComp> roles;
	icomp::TSimSharedComponentPtr<CTestGroupProviderComp> groups;
	icomp::TSimSharedComponentPtr<CHashCalculatorComp> hashCalculator;
	icomp::TSimComponentsFactory<imtauth::CUserInfoComp> userFactory;
	imtbase::IObjectCollection::DataPtr storedUserPtr;
	icomp::TSimSharedComponentPtr<CTestUserControllerComp> controller;
	imtauth::CIdentifiableUserInfo user;
};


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


void CUserCollectionControllerTest::testUpdateInOrganization_GivesNothingFromOutsideOfIt()
{
	const QByteArray reader = QByteArrayLiteral("reader");
	const QByteArray writer = QByteArrayLiteral("writer");
	const QByteArray group = QByteArrayLiteral("globalGroup");

	CFixture fixture;
	fixture.groups->AddGroup(group, s_productId, {QByteArrayLiteral("/Write")});
	fixture.groups->AddGroup("groupA", s_productId, {QByteArrayLiteral("/Write")});
	fixture.user.SetRoles(s_productId, {reader});

	QVERIFY(fixture.Update(s_tenantId, {writer}, {}).contains(writer));

	CFixture groupFixture;
	groupFixture.groups->AddGroup(group, s_productId, {QByteArrayLiteral("/Write")});
	QVERIFY(groupFixture.Update(s_tenantId, {}, {group}).contains(group));

	// The user keeps what it has from outside, and gets what belongs to the organization
	CFixture kept;
	kept.bindings->m_boundIds.insert(writer);
	kept.groups->AddGroup(group, s_productId, {QByteArrayLiteral("/Read")});
	kept.groups->AddGroup("groupA", s_productId, {QByteArrayLiteral("/Write")});
	kept.user.SetRoles(s_productId, {reader});
	kept.user.AddToGroup(group);
	QCOMPARE(kept.Update(s_tenantId, {reader, writer}, {group, QByteArrayLiteral("groupA")}), QString());
	QCOMPARE(ToSet(kept.user.GetRoles(s_productId)), QSet<QByteArray>({reader, writer}));

	// The superuser may give everything
	const CAdminUserInfo admin;
	CFixture superuser;
	superuser.groups->AddGroup(group, s_productId, {QByteArrayLiteral("/Write")});
	QCOMPARE(superuser.Update(s_tenantId, {writer}, {group}, &admin), QString());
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


void CUserCollectionControllerTest::testAdd_MakesTheUserAMember()
{
	CFixture fixture;

	QCOMPARE(fixture.Add(std::nullopt, std::nullopt), QString());

	const imtauth::IUserInfo* userPtr = fixture.GetStoredUser();
	QVERIFY(userPtr != nullptr);
	QVERIFY(!userPtr->MustChangePassword());
	QVERIFY(fixture.memberships->IsMember(s_userId, s_tenantId));
}


/**
	The role also acts outside of the organization, where its scope bounds nobody.
*/
void CUserCollectionControllerTest::testAdd_GivesNothingFromOutsideOfTheOrganization()
{
	const QByteArray writer = QByteArrayLiteral("writer");
	const QByteArray group = QByteArrayLiteral("globalGroup");

	CFixture refused;
	refused.groups->AddGroup(group, s_productId, {QByteArrayLiteral("/Write")});
	QVERIFY(refused.Add(std::nullopt, std::nullopt, {writer}).contains(writer));
	QVERIFY(refused.Add(true, std::nullopt, {}, {group}).contains(group));
	QVERIFY(refused.GetStoredUser() == nullptr);

	CFixture bound;
	bound.bindings->m_boundIds.insert(writer);
	bound.groups->AddGroup("groupA", s_productId, {QByteArrayLiteral("/Write")});
	QCOMPARE(bound.Add(std::nullopt, std::nullopt, {writer}, {QByteArrayLiteral("groupA")}), QString());
	QVERIFY(bound.GetStoredUser() != nullptr);
}


void CUserCollectionControllerTest::testAddWithoutMembership_LeavesTheUserOutside()
{
	CFixture fixture;

	QCOMPARE(fixture.Add(false, std::nullopt), QString());

	QVERIFY(fixture.GetStoredUser() != nullptr);
	QVERIFY(fixture.memberships->m_members.isEmpty());
}


/**
	The scope of the organization does not bound a user outside of it, so the caller cannot give more than it holds within it.
*/
void CUserCollectionControllerTest::testAddWithoutMembership_GivesOnlyWhatTheCallerHolds()
{
	const QByteArrayList scope({QByteArrayLiteral("/Read")});

	CFixture refused;
	QVERIFY(refused.Add(false, std::nullopt, {QByteArrayLiteral("writer")}, {}, scope).contains(QStringLiteral("/Write")));
	QVERIFY(refused.GetStoredUser() == nullptr);

	CFixture held;
	QCOMPARE(held.Add(false, std::nullopt, {QByteArrayLiteral("reader")}, {}, scope), QString());
	const imtauth::IUserInfo* userPtr = held.GetStoredUser();
	QVERIFY(userPtr != nullptr);
	QCOMPARE(userPtr->GetRoles(s_productId), QByteArrayList({QByteArrayLiteral("reader")}));

	// A member with a role of the organization is bounded by the scope itself
	CFixture member;
	member.bindings->m_boundIds.insert(QByteArrayLiteral("writer"));
	QCOMPARE(member.Add(true, std::nullopt, {QByteArrayLiteral("writer")}, {}, scope), QString());
}


void CUserCollectionControllerTest::testAddWithoutMembership_RefusesAnUnreadableGroup()
{
	CFixture fixture;

	QVERIFY(!fixture.Add(false, std::nullopt, {}, {QByteArrayLiteral("unknown")}).isEmpty());
	QVERIFY(fixture.GetStoredUser() == nullptr);
}


/**
	The groups act in every product, and so do their parent groups.
*/
void CUserCollectionControllerTest::testAddWithoutMembership_AGroupGivesOnlyWhatTheCallerHoldsInEveryProduct()
{
	const QByteArrayList scope({QByteArrayLiteral("/Read")});

	CFixture fixture;
	fixture.PrepareOtherProduct();
	fixture.groups->AddGroup("readers", s_otherProductId, {QByteArrayLiteral("/Read")});
	fixture.groups->AddGroup("writers", s_otherProductId, {QByteArrayLiteral("/Write")});
	fixture.groups->AddGroup("rulers", s_otherProductId, {QByteArrayLiteral("/Rule")});
	fixture.groups->AddGroup("subrulers", QByteArray(), {}, "rulers");
	fixture.groups->AddGroup("orphans", QByteArray(), {}, "removed");

	// The caller does not hold it in the organization, or it is outside of the scope of the organization
	const QString refusal = QStringLiteral("The group gives permissions in the product 'OtherProduct' that you do not hold");
	QCOMPARE(fixture.Add(false, std::nullopt, {}, {QByteArrayLiteral("rulers")}, scope), refusal);
	QCOMPARE(fixture.Add(false, std::nullopt, {}, {QByteArrayLiteral("writers")}, scope), refusal);
	QCOMPARE(fixture.Add(false, std::nullopt, {}, {QByteArrayLiteral("writers")}), refusal);
	QCOMPARE(fixture.Add(false, std::nullopt, {}, {QByteArrayLiteral("readers")}, {}), refusal);
	QCOMPARE(fixture.Add(false, std::nullopt, {}, {QByteArrayLiteral("readers"), QByteArrayLiteral("subrulers")}, scope), refusal);
	QCOMPARE(fixture.Add(false, std::nullopt, {}, {QByteArrayLiteral("orphans")}, scope), QStringLiteral("Unable to read the group 'removed'"));
	QVERIFY(fixture.GetStoredUser() == nullptr);

	fixture.hasTokenBoundary = true;
	QVERIFY(!fixture.Add(false, std::nullopt, {}, {QByteArrayLiteral("readers")}, scope).isEmpty());
	QVERIFY(fixture.GetStoredUser() == nullptr);
	fixture.hasTokenBoundary = false;
	QCOMPARE(fixture.Add(false, std::nullopt, {}, {QByteArrayLiteral("readers")}, scope), QString());
	QVERIFY(fixture.GetStoredUser() != nullptr);

	// A member in a group of the organization is bounded by the scope itself
	CFixture member;
	member.bindings->m_boundIds.insert(QByteArrayLiteral("writers"));
	member.groups->AddGroup("writers", s_otherProductId, {QByteArrayLiteral("/Write")});
	QCOMPARE(member.Add(true, std::nullopt, {}, {QByteArrayLiteral("writers")}, scope), QString());
}


void CUserCollectionControllerTest::testAddWithoutMembership_ChecksCurrentProductAndIncompleteReads()
{
	CFixture fixture;
	fixture.groups->AddGroup("writers", s_productId, {"/Write"});
	fixture.groups->AddGroup("child", QByteArray(), {}, "writers");
	fixture.groups->AddGroup("readers", s_otherProductId, {"/Read"});
	QVERIFY(fixture.Add(false, std::nullopt, {}, {"child"}, {"/Read"}).contains(QStringLiteral("/Write")));
	QVERIFY(!fixture.Add(false, std::nullopt, {}, {"readers"}).isEmpty());
	QVERIFY(fixture.GetStoredUser() == nullptr);

	fixture.PrepareOtherProduct();
	fixture.bindings->m_boundIds.remove("otherReader");
	QVERIFY(!fixture.Add(false, std::nullopt, {}, {"readers"}).isEmpty());
	QVERIFY(fixture.GetStoredUser() == nullptr);
}


void CUserCollectionControllerTest::testAdd_RequiresANewPasswordAtTheFirstSignIn()
{
	CFixture fixture;

	QCOMPARE(fixture.Add(std::nullopt, true), QString());

	const imtauth::IUserInfo* userPtr = fixture.GetStoredUser();
	QVERIFY(userPtr != nullptr);
	QVERIFY(!userPtr->GetPasswordHash().isEmpty());
	QVERIFY(userPtr->MustChangePassword());
}


void CUserCollectionControllerTest::testAdd_TellsThatAnotherRequestTookTheLogin()
{
	CFixture fixture;
	fixture.users->isNextRefused = true;
	fixture.users->rivalLogin = s_userId.toUpper();

	QCOMPARE(fixture.Add(false, true), QStringLiteral("Username already exists"));
	QVERIFY(fixture.GetStoredUser() == nullptr);
}


void CUserCollectionControllerTest::testAdd_KeepsTheErrorOfAnotherFailure()
{
	CFixture fixture;
	fixture.users->isNextRefused = true;

	const QString errorMessage = fixture.Add(false, true);
	QVERIFY(!errorMessage.isEmpty());
	QVERIFY(errorMessage != QStringLiteral("Username already exists"));
	QVERIFY(fixture.GetStoredUser() == nullptr);
}


I_ADD_TEST(CUserCollectionControllerTest);


