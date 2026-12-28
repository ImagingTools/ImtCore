// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CStandardRoleManagerTest.h"


// STL includes
#include <algorithm>

// Qt includes
#include <QtCore/QUuid>

// ACF includes
#include <icomp/TModelCompWrap.h>
#include <icomp/TSimComponentWrap.h>
#include <icomp/TSimComponentsFactory.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CProductPermissionSnapshot.h>
#include <imtauth/CRole.h>
#include <imtauth/CTenantEntityBindingComp.h>
#include <imtauth/CTenantEntityBindingManagerComp.h>
#include <imtauth/CTenantInfo.h>
#include <imtauth/CTenantInfoComp.h>
#include <imtauth/CTenantManagerComp.h>
#include <imtauth/CTenantMembershipComp.h>
#include <imtauth/CTenantMembershipManagerComp.h>
#include <imtauth/CUserGroupInfo.h>
#include <imtauth/CUserInfo.h>
#include <imtauth/ISuperuserProvider.h>
#include <imtauthgql/CStandardRoleManagerComp.h>
#include <imtbase/IOperationContext.h>

// Test includes
#include "CTestCollectionComp.h"


/**
	Role collection that binds a new role to the organization of the operation context, as the database delegate does.
*/
class CTestTenantRoleCollectionComp: public CTestCollectionComp
{
public:
	using BaseClass = CTestCollectionComp;

	void SetBindingManager(imtauth::ITenantEntityBindingManager* bindingManagerPtr)
	{
		m_bindingManagerPtr = bindingManagerPtr;
	}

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
		const Id retVal = BaseClass::InsertNewObject(
					typeId,
					name,
					description,
					defaultValuePtr,
					proposedElementId,
					dataMetaInfoPtr,
					elementMetaInfoPtr,
					operationContextPtr);
		if (!retVal.isEmpty() && operationContextPtr != nullptr){
			m_bindingManagerPtr->AddBinding(operationContextPtr->GetTenantId(), "Roles", retVal);
		}

		return retVal;
	}

private:
	imtauth::ITenantEntityBindingManager* m_bindingManagerPtr = nullptr;
};


class CTestSuperuserProviderComp: public icomp::CComponentBase, virtual public imtauth::ISuperuserProvider
{
public:
	using BaseClass = icomp::CComponentBase;

	I_BEGIN_COMPONENT(CTestSuperuserProviderComp);
		I_REGISTER_INTERFACE(imtauth::ISuperuserProvider);
	I_END_COMPONENT;

	// reimplemented (imtauth::ISuperuserProvider)
	virtual ExistsStatus SuperuserExists(QString& /*errorMessage*/) const override
	{
		return ES_UNKNOWN;
	}

	virtual QByteArray GetSuperuserId() const override
	{
		return QByteArrayLiteral("su");
	}
};


class CStandardRoleFixture
{
public:
	using MembershipManagerComp = icomp::TModelCompWrap<imtauth::CTenantMembershipManagerComp>;

	CStandardRoleFixture()
	{
		snapshots->InitComponent();
		tenants->InitComponent();
		memberships->InitComponent();
		users->InitComponent();
		groups->InitComponent();
		bindings->InitComponent();
		superuser->InitComponent();
		roles->SetBindingManager(&bindings.GetImpl());
		roles->InitComponent();

		tenantManager->SetRef("TenantCollection", tenants);
		tenantManager->SetFactory("TenantFactory", &tenantFactory);
		tenantManager->InitComponent();

		membershipManager->SetRef("MembershipCollection", memberships);
		membershipManager->SetFactory("MembershipFactory", &membershipFactory);
		membershipManager->InitComponent();

		manager->SetRef("SnapshotCollection", snapshots);
		manager->SetRef("RoleCollection", roles);
		manager->SetRef("UserCollection", users);
		manager->SetRef("GroupCollection", groups);
		manager->SetRef("TenantManager", tenantManager);
		manager->SetRef("MembershipManager", membershipManager);
		manager->SetRef("TenantEntityBindingManager", bindings);
		manager->SetRef("SuperuserProvider", superuser);
		manager->InitComponent();
	}

	void Publish(const QByteArray& productId, const QByteArray& roleTemplates = QByteArray())
	{
		imtauth::CIdentifiableProductPermissionSnapshot snapshot;
		snapshot.SetProductId(productId);
		QByteArrayList entries;
		const QByteArrayList permissions = {"/Devices/View", "/Devices/Control", "/Reports/View", "/Tools/View"};
		for (const QByteArray& permission : permissions){
			entries.append(R"({"permissionId":")" + permission + R"(","displayName":")" + permission + R"("})");
		}

		snapshot.SetTree(R"({"groups":[{"groupId":"All","groupName":"All","entries":[)" + entries.join(',') + "]}]"
					+ (roleTemplates.isEmpty() ? QByteArray() : ",\"roleTemplates\":" + roleTemplates) + "}");
		snapshots->AddObject("ProductPermissionSnapshot", snapshot, NewId());
	}

	void PublishStandard()
	{
		Publish("Product", R"({"roles":[)"
					R"({"roleId":"Viewer","names":[{"languageId":"ru","name":"ViewerRu"},{"languageId":"en","name":"ViewerEn"}],"permissions":["/Devices/View"]},)"
					R"({"roleId":"Operator","names":[{"languageId":"ru","name":"OperatorRu"}],"permissions":["/Devices/View","/Reports/View"]},)"
					R"({"roleId":"Chief","names":[{"languageId":"ru","name":"ChiefRu"}],"permissions":["/Devices/View","/Devices/Control"],"rootOnly":true},)"
					R"({"roleId":"Admin","names":[{"languageId":"ru","name":"AdminRu"}],"permissions":["/Devices/View","/Reports/View"],"rootPermissions":["/Tools/View"]}],)"
					R"("defaultRoleId":"Viewer","rootOrganizationName":"Root organization"})");
	}

	QByteArray AddTenant(const QByteArrayList& permissions = QByteArrayList(), const QByteArray& parentTenantId = QByteArray(), const QByteArray& ownerId = QByteArray())
	{
		imtauth::CIdentifiableTenantInfo tenant;
		tenant.SetTenantId(NewId());
		tenant.SetTenantName(QString::fromUtf8(tenant.GetTenantId()));
		tenant.SetOwnerId(ownerId);
		tenant.SetParentTenantId(parentTenantId);
		tenant.SetTenantPermissions(permissions);

		return tenants->AddObject("Tenant", tenant, tenant.GetTenantId());
	}

	QByteArray AddUser(const QByteArray& login, const QByteArrayList& roleIds = QByteArrayList(), const QByteArray& groupId = QByteArray())
	{
		imtauth::CIdentifiableUserInfo user;
		user.SetObjectUuid(NewId());
		user.SetId(login);
		user.SetRoles("Product", roleIds);
		if (!groupId.isEmpty()){
			user.AddToGroup(groupId);
		}

		return users->AddObject("User", user, user.GetObjectUuid());
	}

	QByteArrayList GetUserRoles(const QByteArray& userId)
	{
		imtbase::IObjectCollection::DataPtr dataPtr;
		users->GetObjectData(userId, dataPtr);
		const imtauth::IUserInfo* userPtr = dynamic_cast<const imtauth::IUserInfo*>(dataPtr.GetPtr());

		return userPtr != nullptr ? userPtr->GetRoles("Product") : QByteArrayList();
	}

	/**
		The roles of the organization: the ID and the sorted permissions.
	*/
	QMap<QByteArray, QByteArrayList> GetRoles(const QByteArray& tenantId)
	{
		QMap<QByteArray, QByteArrayList> retVal;
		const QByteArrayList roleUuids = bindings->GetEntityIds(tenantId, "Roles");
		for (const QByteArray& roleUuid : roleUuids){
			imtbase::IObjectCollection::DataPtr dataPtr;
			const imtauth::IRole* rolePtr = roles->GetObjectData(roleUuid, dataPtr) ? dynamic_cast<const imtauth::IRole*>(dataPtr.GetPtr()) : nullptr;
			if (rolePtr != nullptr){
				QByteArrayList permissions = rolePtr->GetLocalPermissions();
				std::sort(permissions.begin(), permissions.end());
				retVal.insert(rolePtr->GetRoleId(), permissions);
				names.insert(rolePtr->GetRoleId(), rolePtr->GetRoleName());
				uuids.insert(rolePtr->GetRoleId(), roleUuid);
			}
		}

		return retVal;
	}

	static QByteArray NewId()
	{
		return QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	}

	icomp::TSimSharedComponentPtr<CTestCollectionComp> snapshots;
	icomp::TSimSharedComponentPtr<CTestCollectionComp> tenants;
	icomp::TSimSharedComponentPtr<CTestCollectionComp> memberships;
	icomp::TSimSharedComponentPtr<CTestCollectionComp> users;
	icomp::TSimSharedComponentPtr<CTestCollectionComp> groups;
	icomp::TSimSharedComponentPtr<CTestTenantRoleCollectionComp> roles;
	icomp::TSimSharedComponentPtr<CTestBindingManagerComp> bindings;
	icomp::TSimSharedComponentPtr<CTestSuperuserProviderComp> superuser;
	icomp::TSimComponentsFactory<imtauth::CTenantInfoComp> tenantFactory;
	icomp::TSimSharedComponentPtr<imtauth::CTenantManagerComp> tenantManager;
	icomp::TSimComponentsFactory<imtauth::CTenantMembershipComp> membershipFactory;
	icomp::TSimSharedComponentPtr<MembershipManagerComp> membershipManager;
	icomp::TSimSharedComponentPtr<imtauthgql::CStandardRoleManagerComp> manager;

	/// Filled by GetRoles()
	QMap<QByteArray, QString> names;
	QMap<QByteArray, QByteArray> uuids;
};


using RoleMap = QMap<QByteArray, QByteArrayList>;


// private slots

void CStandardRoleManagerTest::testSetUpOrganization_CreatesTheRolesOfTheProduct()
{
	CStandardRoleFixture fixture;
	fixture.PublishStandard();
	fixture.Publish("OtherProduct", R"({"roles":[{"roleId":"Foreign","names":[],"permissions":["/Devices/View"]}]})");
	const QByteArray tenantId = fixture.AddTenant({"/Own"});

	QVERIFY(fixture.manager->SetUpOrganization(tenantId, "Product", "en", false));

	// The role of the administrator has the permissions of the operator here, so it is not made a second time
	QCOMPARE(fixture.GetRoles(tenantId), RoleMap({{"Viewer", {"/Devices/View"}}, {"Operator", {"/Devices/View", "/Reports/View"}}}));
	QCOMPARE(fixture.names.value("Viewer"), QStringLiteral("ViewerEn"));
	QCOMPARE(fixture.names.value("Operator"), QStringLiteral("OperatorRu"));
	QCOMPARE(fixture.tenantManager->GetTenantPermissions(tenantId), QByteArrayList({"/Own", "/Devices/View", "/Reports/View"}));
}


void CStandardRoleManagerTest::testSetUpOrganization_ProductWithoutTemplatesCreatesNothing()
{
	CStandardRoleFixture fixture;
	fixture.PublishStandard();
	fixture.Publish("Plain");
	const QByteArray tenantId = fixture.AddTenant({"/Own"});

	QVERIFY(fixture.manager->SetUpOrganization(tenantId, "Plain", "en", false));
	QVERIFY(fixture.manager->SetUpOrganization(tenantId, "Unknown", "en", false));
	QVERIFY(fixture.manager->SetUpOrganization(tenantId, QByteArray(), "en", false));

	QVERIFY(fixture.GetRoles(tenantId).isEmpty());
	QCOMPARE(fixture.tenantManager->GetTenantPermissions(tenantId), QByteArrayList({"/Own"}));
	QVERIFY(fixture.manager->EnsureRootOrganization("Plain").isEmpty());
}


void CStandardRoleManagerTest::testSetUpOrganization_ChosenPermissionsLimitTheRoles()
{
	CStandardRoleFixture fixture;
	fixture.PublishStandard();
	const QByteArray tenantId = fixture.AddTenant({"/Reports/View"});

	QVERIFY(fixture.manager->SetUpOrganization(tenantId, "Product", "ru", true));

	QCOMPARE(fixture.GetRoles(tenantId), RoleMap({{"Operator", {"/Reports/View"}}}));
	QCOMPARE(fixture.tenantManager->GetTenantPermissions(tenantId), QByteArrayList({"/Reports/View"}));
}


void CStandardRoleManagerTest::testSetUpOrganization_ParentLimitsThePermissions()
{
	CStandardRoleFixture fixture;
	fixture.PublishStandard();
	const QByteArray parentId = fixture.AddTenant({"/Devices/View"});
	const QByteArray tenantId = fixture.AddTenant({}, parentId);

	QVERIFY(fixture.manager->SetUpOrganization(tenantId, "Product", "ru", false));

	QCOMPARE(fixture.tenantManager->GetTenantPermissions(tenantId), QByteArrayList({"/Devices/View"}));
	QCOMPARE(fixture.GetRoles(tenantId), RoleMap({{"Viewer", {"/Devices/View"}}}));
}


void CStandardRoleManagerTest::testSetUpOrganization_UnreadableParentPreservesScope()
{
	CStandardRoleFixture fixture;
	fixture.PublishStandard();
	const QByteArray parentId = fixture.AddTenant({"/Own", "/Devices/View"});
	const QByteArray tenantId = fixture.AddTenant({"/Own"}, parentId);
	fixture.tenants->SetLoadFailingIds({parentId});

	QVERIFY(!fixture.manager->SetUpOrganization(tenantId, "Product", "en", false));
	QCOMPARE(fixture.tenantManager->GetTenantPermissions(tenantId), QByteArrayList({"/Own"}));
	QVERIFY(fixture.GetRoles(tenantId).isEmpty());
}


void CStandardRoleManagerTest::testSetUpOrganization_DefaultWinsWhenScopesCoincide()
{
	CStandardRoleFixture fixture;
	fixture.Publish("Product", R"({"roles":[)"
				R"({"roleId":"Operator","names":[],"permissions":["/Devices/View","/Reports/View"]},)"
				R"({"roleId":"Viewer","names":[],"permissions":["/Devices/View"]}],"defaultRoleId":"Viewer"})");
	const QByteArray tenantId = fixture.AddTenant({"/Devices/View"});

	QVERIFY(fixture.manager->SetUpOrganization(tenantId, "Product", "en", true));
	QCOMPARE(fixture.GetRoles(tenantId), RoleMap({{"Viewer", {"/Devices/View"}}}));

	const QByteArray userId = fixture.AddUser("user");
	QVERIFY(!fixture.membershipManager->AddMembership(userId, tenantId).isEmpty());
	QCOMPARE(fixture.GetUserRoles(userId), QByteArrayList({fixture.uuids.value("Viewer")}));
}


void CStandardRoleManagerTest::testSetUpOrganization_RemovedRoleDoesNotComeBack()
{
	CStandardRoleFixture fixture;
	fixture.PublishStandard();
	const QByteArray tenantId = fixture.AddTenant();
	QVERIFY(fixture.manager->SetUpOrganization(tenantId, "Product", "ru", false));
	QCOMPARE(fixture.GetRoles(tenantId).size(), 2);
	QVERIFY(fixture.roles->RemoveElements({fixture.uuids.value("Operator")}));
	fixture.bindings->RemoveBinding(tenantId, "Roles", fixture.uuids.value("Operator"));

	// A new publication and a new member change nothing in the organization
	fixture.manager->EnsureRootOrganization("Product");
	fixture.membershipManager->AddMembership(fixture.AddUser("user"), tenantId);

	QCOMPARE(fixture.GetRoles(tenantId).keys(), QByteArrayList({"Viewer"}));
}


void CStandardRoleManagerTest::testSetUpOrganization_IgnoresPermissionsTheProductMayNotGive()
{
	CStandardRoleFixture fixture;
	fixture.Publish("Product", R"({"roles":[{"roleId":"Bad","names":[],"permissions":["/Devices/View","/Foreign/Edit","/OrganizationManagement/Members/View"]}]})");
	const QByteArray tenantId = fixture.AddTenant({"/Devices/View", "/Foreign/Edit", "/OrganizationManagement/Members/View"});

	QVERIFY(fixture.manager->SetUpOrganization(tenantId, "Product", "ru", true));

	QCOMPARE(fixture.GetRoles(tenantId), RoleMap({{"Bad", {"/Devices/View"}}}));
	QCOMPARE(fixture.names.value("Bad"), QStringLiteral("Bad"));
}


void CStandardRoleManagerTest::testNewMember_GetsTheDefaultRole()
{
	CStandardRoleFixture fixture;
	fixture.PublishStandard();
	const QByteArray tenantId = fixture.AddTenant();
	const QByteArray otherTenantId = fixture.AddTenant();
	QVERIFY(fixture.manager->SetUpOrganization(tenantId, "Product", "ru", false));
	QVERIFY(fixture.manager->SetUpOrganization(otherTenantId, "Product", "ru", false));

	const QByteArray userId = fixture.AddUser("user");
	QVERIFY(!fixture.membershipManager->AddMembership(userId, tenantId).isEmpty());

	fixture.GetRoles(tenantId);
	const QByteArray viewerId = fixture.uuids.value("Viewer");
	QCOMPARE(fixture.GetUserRoles(userId), QByteArrayList({viewerId}));

	// A role in one organization is none in another
	QVERIFY(!fixture.membershipManager->AddMembership(userId, otherTenantId).isEmpty());
	fixture.GetRoles(otherTenantId);
	const QByteArray otherViewerId = fixture.uuids.value("Viewer");
	QVERIFY(otherViewerId != viewerId);
	QByteArrayList expectedRoles = {viewerId, otherViewerId};
	std::sort(expectedRoles.begin(), expectedRoles.end());
	QByteArrayList userRoles = fixture.GetUserRoles(userId);
	std::sort(userRoles.begin(), userRoles.end());
	QCOMPARE(userRoles, expectedRoles);
}


void CStandardRoleManagerTest::testNewMember_KeepsTheOriginalDefaultAfterRepublication()
{
	CStandardRoleFixture fixture;
	fixture.PublishStandard();
	const QByteArray tenantId = fixture.AddTenant();
	QVERIFY(fixture.manager->SetUpOrganization(tenantId, "Product", "en", false));
	fixture.GetRoles(tenantId);
	const QByteArray originalRole = fixture.uuids.value("Viewer");

	QVERIFY(fixture.snapshots->RemoveElements(fixture.snapshots->GetElementIds()));
	fixture.Publish("Product", R"({"roles":[{"roleId":"Operator","names":[],"permissions":["/Reports/View"]}],"defaultRoleId":"Operator"})");
	const QByteArray otherTenant = fixture.AddTenant();
	QVERIFY(fixture.manager->SetUpOrganization(otherTenant, "Product", "en", false));
	fixture.GetRoles(otherTenant);
	fixture.snapshots->ResetLoadCount();

	const QByteArray firstId = fixture.AddUser("first");
	const QByteArray secondId = fixture.AddUser("second");
	QVERIFY(!fixture.membershipManager->AddMembership(firstId, tenantId).isEmpty());
	QVERIFY(!fixture.membershipManager->AddMembership(secondId, otherTenant).isEmpty());
	QCOMPARE(fixture.GetUserRoles(firstId), QByteArrayList({originalRole}));
	QCOMPARE(fixture.GetUserRoles(secondId), QByteArrayList({fixture.uuids.value("Operator")}));
	QCOMPARE(fixture.snapshots->GetSelectionCount(), 0);
}


void CStandardRoleManagerTest::testNewMember_OnlyMembersCanReceiveTheDefaultInAnOpenDocument()
{
	CStandardRoleFixture fixture;
	fixture.PublishStandard();
	const QByteArray userId = fixture.AddUser("user");
	const QByteArray tenantId = fixture.AddTenant();
	QVERIFY(fixture.manager->SetUpOrganization(tenantId, "Product", "en", false));
	imtauth::CIdentifiableUserInfo document;
	document.SetObjectUuid(userId);
	QVERIFY(!fixture.manager->AddDefaultRoles(tenantId, document));
	QVERIFY(document.GetRoles("Product").isEmpty());

	QVERIFY(!fixture.membershipManager->AddMembership(userId, tenantId).isEmpty());
	QVERIFY(fixture.manager->AddDefaultRoles(tenantId, document));
	QCOMPARE(document.GetRoles("Product"), fixture.GetUserRoles(userId));
	QVERIFY(!fixture.manager->AddDefaultRoles(tenantId, document));
}


void CStandardRoleManagerTest::testNewMember_KeepsTheRolesGivenBefore()
{
	CStandardRoleFixture fixture;
	fixture.PublishStandard();
	const QByteArray tenantId = fixture.AddTenant();
	QVERIFY(fixture.manager->SetUpOrganization(tenantId, "Product", "ru", false));
	fixture.GetRoles(tenantId);
	const QByteArray operatorId = fixture.uuids.value("Operator");

	const QByteArray userId = fixture.AddUser("user", {operatorId});
	QVERIFY(!fixture.membershipManager->AddMembership(userId, tenantId).isEmpty());

	QCOMPARE(fixture.GetUserRoles(userId), QByteArrayList({operatorId}));
}


void CStandardRoleManagerTest::testNewMember_OnlyRolesBoundToTheOrganizationCountThroughGroups()
{
	CStandardRoleFixture fixture;
	fixture.PublishStandard();
	const QByteArray tenantId = fixture.AddTenant();
	QVERIFY(fixture.manager->SetUpOrganization(tenantId, "Product", "en", false));
	fixture.GetRoles(tenantId);

	const QByteArray parentId = fixture.NewId();
	imtauth::CIdentifiableUserGroupInfo parent;
	parent.SetRoles("Product", {fixture.uuids.value("Operator")});
	QCOMPARE(fixture.groups->AddObject("UserGroup", parent, parentId), parentId);
	fixture.bindings->AddBinding(tenantId, "UserGroups", parentId);

	const QByteArray groupId = fixture.NewId();
	imtauth::CIdentifiableUserGroupInfo group;
	group.SetRoles("Product", {fixture.NewId()});
	group.AddParentGroup(parentId);
	QCOMPARE(fixture.groups->AddObject("UserGroup", group, groupId), groupId);
	fixture.bindings->AddBinding(tenantId, "UserGroups", groupId);

	const QByteArray firstId = fixture.AddUser("first", {}, groupId);
	QVERIFY(!fixture.membershipManager->AddMembership(firstId, tenantId).isEmpty());
	QVERIFY(fixture.GetUserRoles(firstId).isEmpty());

	fixture.bindings->RemoveBinding(tenantId, "UserGroups", parentId);
	const QByteArray secondId = fixture.AddUser("second", {}, groupId);
	QVERIFY(!fixture.membershipManager->AddMembership(secondId, tenantId).isEmpty());
	QCOMPARE(fixture.GetUserRoles(secondId), QByteArrayList({fixture.uuids.value("Viewer")}));
}


void CStandardRoleManagerTest::testNewMember_UnreadableGroupBindingAddsNothing()
{
	CStandardRoleFixture fixture;
	fixture.PublishStandard();
	const QByteArray tenantId = fixture.AddTenant();
	QVERIFY(fixture.manager->SetUpOrganization(tenantId, "Product", "en", false));
	const QByteArray groupId = fixture.NewId();
	imtauth::CIdentifiableUserGroupInfo group;
	QCOMPARE(fixture.groups->AddObject("UserGroup", group, groupId), groupId);
	fixture.bindings->SetUnreadableEntity(groupId);

	const QByteArray userId = fixture.AddUser("user", {}, groupId);
	QVERIFY(!fixture.membershipManager->AddMembership(userId, tenantId).isEmpty());
	QVERIFY(fixture.GetUserRoles(userId).isEmpty());
}


void CStandardRoleManagerTest::testNewMember_MissingDefaultRoleWithStaleBindingIsNotGiven()
{
	CStandardRoleFixture fixture;
	fixture.PublishStandard();
	const QByteArray tenantId = fixture.AddTenant();
	QVERIFY(fixture.manager->SetUpOrganization(tenantId, "Product", "en", false));
	fixture.GetRoles(tenantId);
	QVERIFY(fixture.roles->RemoveElements({fixture.uuids.value("Viewer")}));

	const QByteArray userId = fixture.AddUser("user");
	QVERIFY(!fixture.membershipManager->AddMembership(userId, tenantId).isEmpty());
	QVERIFY(fixture.GetUserRoles(userId).isEmpty());
}


void CStandardRoleManagerTest::testDefaultBindings_VerifyTenantAndTypeWhenFilterIsIgnored()
{
	icomp::TSimSharedComponentPtr<CTestCollectionComp> bindings;
	icomp::TSimComponentsFactory<imtauth::CTenantEntityBindingComp> factory;
	icomp::TSimSharedComponentPtr<imtauth::CTenantEntityBindingManagerComp> manager;
	bindings->InitComponent();
	bindings->SetFilterSupported(false);
	manager->SetRef("BindingsCollection", bindings);
	manager->SetFactory("BindingFactory", &factory);
	manager->InitComponent();

	QVERIFY(manager->AddBinding("first", "Roles", "operator"));
	QVERIFY(manager->AddBinding("first", imtauth::s_defaultRoleEntityType, "viewer"));
	QVERIFY(manager->AddBinding("second", imtauth::s_defaultRoleEntityType, "other"));
	QCOMPARE(manager->GetEntityIds("first", imtauth::s_defaultRoleEntityType), QByteArrayList({"viewer"}));
}


void CStandardRoleManagerTest::testNewMember_UnreadableBindingsAddNothing()
{
	CStandardRoleFixture fixture;
	fixture.PublishStandard();
	const QByteArray tenantId = fixture.AddTenant();
	QVERIFY(fixture.manager->SetUpOrganization(tenantId, "Product", "ru", false));

	const QByteArray userId = fixture.AddUser("user");
	fixture.bindings->SetReadable(false);
	QVERIFY(!fixture.membershipManager->AddMembership(userId, tenantId).isEmpty());

	QVERIFY(fixture.GetUserRoles(userId).isEmpty());
}


void CStandardRoleManagerTest::testNewMember_OwnerGetsNoRole()
{
	CStandardRoleFixture fixture;
	fixture.PublishStandard();
	const QByteArray ownerId = fixture.AddUser("owner");
	const QByteArray tenantId = fixture.AddTenant({}, QByteArray(), ownerId);
	QVERIFY(fixture.manager->SetUpOrganization(tenantId, "Product", "ru", false));

	QVERIFY(!fixture.membershipManager->AddMembership(ownerId, tenantId).isEmpty());

	QVERIFY(fixture.GetUserRoles(ownerId).isEmpty());
	imtauth::CIdentifiableUserInfo document;
	document.SetObjectUuid(ownerId);
	QVERIFY(!fixture.manager->AddDefaultRoles(tenantId, document));
	QVERIFY(document.GetRoles("Product").isEmpty());
}


void CStandardRoleManagerTest::testNewMember_RemovedDefaultRoleIsNotGiven()
{
	CStandardRoleFixture fixture;
	fixture.PublishStandard();
	const QByteArray tenantId = fixture.AddTenant();
	QVERIFY(fixture.manager->SetUpOrganization(tenantId, "Product", "ru", false));
	fixture.GetRoles(tenantId);
	fixture.bindings->RemoveBinding(tenantId, "Roles", fixture.uuids.value("Viewer"));

	const QByteArray userId = fixture.AddUser("user");
	QVERIFY(!fixture.membershipManager->AddMembership(userId, tenantId).isEmpty());

	QVERIFY(fixture.GetUserRoles(userId).isEmpty());
}


void CStandardRoleManagerTest::testRootOrganization_IsCreatedOnACleanInstallation()
{
	CStandardRoleFixture fixture;
	fixture.PublishStandard();
	const QByteArray superuserId = fixture.AddUser("su");
	QVERIFY(fixture.tenantManager->EnsureSystemTenant());

	const QByteArray rootId = fixture.manager->EnsureRootOrganization("Product");

	QVERIFY(!rootId.isEmpty());
	const imtauth::ITenantInfoUniquePtr tenantPtr = fixture.tenantManager->GetTenant(rootId);
	QVERIFY(tenantPtr.IsValid());
	QCOMPARE(tenantPtr->GetTenantName(), QStringLiteral("Root organization"));
	QCOMPARE(tenantPtr->GetOwnerId(), superuserId);
	QVERIFY(fixture.membershipManager->IsMember(superuserId, rootId));
	QCOMPARE(fixture.GetRoles(rootId), RoleMap({
				{"Viewer", {"/Devices/View"}},
				{"Operator", {"/Devices/View", "/Reports/View"}},
				{"Chief", {"/Devices/Control", "/Devices/View"}},
				{"Admin", {"/Devices/View", "/Reports/View", "/Tools/View"}}}));

	// The next publication finds it
	QCOMPARE(fixture.manager->EnsureRootOrganization("Product"), rootId);
	QCOMPARE(fixture.tenants->GetElementsCount(), 2);
	QCOMPARE(fixture.GetRoles(rootId).size(), 4);
}


void CStandardRoleManagerTest::testRootOrganization_IsNotCreatedBesidesAnother()
{
	CStandardRoleFixture fixture;
	fixture.PublishStandard();
	fixture.AddUser("su");
	fixture.AddTenant();

	QVERIFY(fixture.manager->EnsureRootOrganization("Product").isEmpty());
	QCOMPARE(fixture.tenants->GetElementsCount(), 1);
}


void CStandardRoleManagerTest::testRootOrganization_PartnerWithSameIdIsNotTheRoot()
{
	CStandardRoleFixture clean;
	clean.PublishStandard();
	clean.AddUser("su");
	const QByteArray rootId = clean.manager->EnsureRootOrganization("Product");
	QVERIFY(!rootId.isEmpty());

	// A partner can be created with an ID supplied by its creator.
	CStandardRoleFixture fixture;
	fixture.PublishStandard();
	fixture.AddUser("su");
	const QByteArray creatorId = fixture.AddTenant();
	const QByteArray ownerId = fixture.AddUser("owner");
	QCOMPARE(fixture.tenantManager->CreatePartnerTenant(rootId, "Partner", {}, ownerId, creatorId,
				{"/Devices/View", "/Devices/Control", "/Reports/View", "/Tools/View"}), rootId);
	QVERIFY(fixture.manager->SetUpOrganization(rootId, "Product", "en", true));
	QCOMPARE(fixture.GetRoles(rootId).keys(), QByteArrayList({"Operator", "Viewer"}));
	QVERIFY(fixture.manager->EnsureRootOrganization("Product").isEmpty());
}


void CStandardRoleManagerTest::testRootOrganization_BlankNameCreatesNothing()
{
	CStandardRoleFixture fixture;
	fixture.Publish("Product", R"({"roles":[],"rootOrganizationName":"   "})");
	fixture.AddUser("su");
	QVERIFY(fixture.manager->EnsureRootOrganization("Product").isEmpty());
	QCOMPARE(fixture.tenants->GetElementsCount(), 0);
}


void CStandardRoleManagerTest::testRootOrganization_UnreadStorageCreatesNothing()
{
	CStandardRoleFixture fixture;
	fixture.PublishStandard();
	fixture.AddUser("su");
	fixture.AddTenant();

	fixture.tenants->SetSelectionFailing(true);
	QVERIFY(fixture.manager->EnsureRootOrganization("Product").isEmpty());
	fixture.tenants->SetSelectionFailing(false);

	QCOMPARE(fixture.tenants->GetElementsCount(), 1);
}


void CStandardRoleManagerTest::testRootOrganization_NeedsTheSuperuser()
{
	CStandardRoleFixture fixture;
	fixture.PublishStandard();

	QVERIFY(fixture.manager->EnsureRootOrganization("Product").isEmpty());
	QCOMPARE(fixture.tenants->GetElementsCount(), 0);

	fixture.AddUser("su");
	QVERIFY(!fixture.manager->EnsureRootOrganization("Product").isEmpty());
}


void CStandardRoleManagerTest::testRootOrganization_VerifiesTheSelectedUser()
{
	CStandardRoleFixture fixture;
	fixture.PublishStandard();
	fixture.users->SetFilterSupported(false);
	fixture.AddUser("ordinary");

	QVERIFY(fixture.manager->EnsureRootOrganization("Product").isEmpty());
	QCOMPARE(fixture.tenants->GetElementsCount(), 0);
}


void CStandardRoleManagerTest::testRootOrganization_UnreadableSuperuserCreatesNothing()
{
	CStandardRoleFixture fixture;
	fixture.PublishStandard();
	const QByteArray superuserId = fixture.AddUser("su");
	fixture.users->SetLoadFailingIds({superuserId});

	QVERIFY(fixture.manager->EnsureRootOrganization("Product").isEmpty());
	QCOMPARE(fixture.tenants->GetElementsCount(), 0);
}


void CStandardRoleManagerTest::testRootOrganization_RemovedOneDoesNotComeBack()
{
	CStandardRoleFixture fixture;
	fixture.PublishStandard();
	fixture.AddUser("su");
	const QByteArray rootId = fixture.manager->EnsureRootOrganization("Product");
	QVERIFY(!rootId.isEmpty());
	QVERIFY(fixture.tenantManager->RemoveTenant(rootId));
	fixture.tenants->SetReservedIds({rootId});

	QVERIFY(fixture.manager->EnsureRootOrganization("Product").isEmpty());
	QCOMPARE(fixture.tenants->GetElementsCount(), 0);
}


I_ADD_TEST(CStandardRoleManagerTest);


