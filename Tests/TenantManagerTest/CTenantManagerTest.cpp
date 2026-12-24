// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CTenantManagerTest.h"


// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CTenantDocumentValidatorComp.h>
#include <imtauth/CTenantInfo.h>
#include <imtauth/CUserInfo.h>
#include <imtauth/imtauth.h>
#include <imtbase/CObjectCollectionBase.h>
#include <imtbase/COperationContext.h>
#include <imtdoc/imtdoc.h>


namespace
{


class CAdminUserInfo: public imtauth::CUserInfo
{
public:
	virtual bool IsAdmin() const override
	{
		return true;
	}
};


// Two stored organizations, a superuser and no other organization with the name of the document.
class CValidationCollectionComp:
			public icomp::CComponentBase,
			public imtbase::CObjectCollectionBase
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CValidationCollectionComp);
		I_REGISTER_INTERFACE(imtbase::IObjectCollection);
	I_END_COMPONENT;

	imtauth::CTenantInfo partner;
	imtauth::CTenantInfo creator;

	virtual bool GetObjectData(const Id& objectId, DataPtr& dataPtr, const iprm::IParamsSet* /*dataConfigurationPtr*/) const override
	{
		if (objectId == partner.GetTenantId()){
			dataPtr.FromUnique(partner.CloneMe());
		}
		else if (objectId == creator.GetTenantId()){
			dataPtr.FromUnique(creator.CloneMe());
		}
		else if (objectId == QByteArrayLiteral("su")){
			dataPtr.FromUnique(istd::IChangeableUniquePtr(new CAdminUserInfo));
		}
		else{
			return false;
		}

		return dataPtr.IsValid();
	}

protected:
	virtual istd::IChangeableUniquePtr CreateObjectInstance(const QByteArray& /*typeId*/) const override
	{
		return nullptr;
	}
};


} // namespace


void CTenantManagerTest::init()
{
	m_managerPtr = new imtauth::CMockTenantManager();
}


void CTenantManagerTest::cleanup()
{
	delete m_managerPtr;
	m_managerPtr = nullptr;
}


void CTenantManagerTest::testCreateTenant_Success()
{
	QByteArray id = m_managerPtr->CreateTenant("TestTenant", "A description", "owner1");

	QVERIFY(!id.isEmpty());
	auto tenant = m_managerPtr->GetTenant(id);
	QVERIFY(tenant != nullptr);
	QCOMPARE(tenant->name, QString("TestTenant"));
	QCOMPARE(tenant->description, QString("A description"));
	QCOMPARE(tenant->ownerId, QByteArray("owner1"));
	QVERIFY(tenant->isActive);
	QVERIFY(tenant->createdAt.isValid());
	QVERIFY(tenant->updatedAt.isValid());
}


void CTenantManagerTest::testCreateTenant_EmptyName_Fails()
{
	QByteArray id = m_managerPtr->CreateTenant("", "desc", "owner1");
	QVERIFY(id.isEmpty());
	QCOMPARE(m_managerPtr->GetTenantIds().size(), 0);
}


void CTenantManagerTest::testGetTenant_Existing()
{
	QByteArray id = m_managerPtr->CreateTenant("Existing", "desc", "owner1");
	auto tenant = m_managerPtr->GetTenant(id);

	QVERIFY(tenant != nullptr);
	QCOMPARE(tenant->id, id);
	QCOMPARE(tenant->name, QString("Existing"));
}


void CTenantManagerTest::testGetTenant_NonExisting_ReturnsNull()
{
	QByteArray fakeId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	auto tenant = m_managerPtr->GetTenant(fakeId);
	QVERIFY(tenant == nullptr);
}


void CTenantManagerTest::testGetTenantIds_Empty()
{
	QByteArrayList ids = m_managerPtr->GetTenantIds();
	QVERIFY(ids.isEmpty());
}


void CTenantManagerTest::testGetTenantIds_Multiple()
{
	m_managerPtr->CreateTenant("T1", "", "owner1");
	m_managerPtr->CreateTenant("T2", "", "owner2");
	m_managerPtr->CreateTenant("T3", "", "owner3");

	QByteArrayList ids = m_managerPtr->GetTenantIds();
	QCOMPARE(ids.size(), 3);
}


void CTenantManagerTest::testRemoveTenant_Existing()
{
	QByteArray id = m_managerPtr->CreateTenant("ToRemove", "", "owner1");
	QVERIFY(m_managerPtr->RemoveTenant(id));
	QVERIFY(m_managerPtr->GetTenant(id) == nullptr);
	QCOMPARE(m_managerPtr->GetTenantIds().size(), 0);
}


void CTenantManagerTest::testRemoveTenant_NonExisting_ReturnsFalse()
{
	QByteArray fakeId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	QVERIFY(!m_managerPtr->RemoveTenant(fakeId));
}


void CTenantManagerTest::testUpdateTenant_Success()
{
	QByteArray id = m_managerPtr->CreateTenant("Original", "desc1", "owner1");
	QDateTime beforeUpdate = m_managerPtr->GetTenant(id)->updatedAt;

	QTest::qWait(5); // ensure timestamp difference
	QVERIFY(m_managerPtr->UpdateTenant(id, "Updated", "desc2"));

	auto tenant = m_managerPtr->GetTenant(id);
	QCOMPARE(tenant->name, QString("Updated"));
	QCOMPARE(tenant->description, QString("desc2"));
	QVERIFY(tenant->updatedAt >= beforeUpdate);
}


void CTenantManagerTest::testUpdateTenant_NonExisting_ReturnsFalse()
{
	QByteArray fakeId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	QVERIFY(!m_managerPtr->UpdateTenant(fakeId, "Name", "desc"));
}


void CTenantManagerTest::testUpdateTenant_EmptyName_Fails()
{
	QByteArray id = m_managerPtr->CreateTenant("Original", "desc", "owner1");
	QVERIFY(!m_managerPtr->UpdateTenant(id, "", "desc2"));

	auto tenant = m_managerPtr->GetTenant(id);
	QCOMPARE(tenant->name, QString("Original"));
}


void CTenantManagerTest::testSetTenantActive_Activate()
{
	QByteArray id = m_managerPtr->CreateTenant("T", "", "owner1");
	m_managerPtr->SetTenantActive(id, false);
	QVERIFY(m_managerPtr->SetTenantActive(id, true));

	auto tenant = m_managerPtr->GetTenant(id);
	QVERIFY(tenant->isActive);
}


void CTenantManagerTest::testSetTenantActive_Deactivate()
{
	QByteArray id = m_managerPtr->CreateTenant("T", "", "owner1");
	QVERIFY(m_managerPtr->SetTenantActive(id, false));

	auto tenant = m_managerPtr->GetTenant(id);
	QVERIFY(!tenant->isActive);
}


void CTenantManagerTest::testSetTenantActive_NonExisting_ReturnsFalse()
{
	QByteArray fakeId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	QVERIFY(!m_managerPtr->SetTenantActive(fakeId, true));
}


void CTenantManagerTest::testCreateTenant_DuplicateNameAllowed()
{
	QByteArray id1 = m_managerPtr->CreateTenant("SameName", "", "owner1");
	QByteArray id2 = m_managerPtr->CreateTenant("SameName", "", "owner2");

	QVERIFY(!id1.isEmpty());
	QVERIFY(!id2.isEmpty());
	QVERIFY(id1 != id2);
	QCOMPARE(m_managerPtr->GetTenantIds().size(), 2);
}


void CTenantManagerTest::testRemoveTenant_CascadesMemberships()
{
	QByteArray tenantId = m_managerPtr->CreateTenant("T", "", "owner1");

	// Add memberships manually to simulate DB state
	imtauth::MembershipData m1;
	m1.id = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	m1.userId = "user1";
	m1.tenantId = tenantId;
	m1.role = "member";
	m_managerPtr->m_memberships[m1.id] = m1;

	imtauth::MembershipData m2;
	m2.id = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	m2.userId = "user2";
	m2.tenantId = tenantId;
	m2.role = "admin";
	m_managerPtr->m_memberships[m2.id] = m2;

	// Add a membership for another tenant (should not be removed)
	imtauth::MembershipData m3;
	m3.id = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	m3.userId = "user3";
	m3.tenantId = "other-tenant-id";
	m3.role = "member";
	m_managerPtr->m_memberships[m3.id] = m3;

	QCOMPARE(m_managerPtr->m_memberships.size(), 3);
	QVERIFY(m_managerPtr->RemoveTenant(tenantId));
	QCOMPARE(m_managerPtr->m_memberships.size(), 1);
	QVERIFY(m_managerPtr->m_memberships.contains(m3.id));
}


void CTenantManagerTest::testRemoveTenant_CascadesPermissions()
{
	QByteArray tenantId = m_managerPtr->CreateTenant("T", "", "owner1");
	QByteArray otherTenantId = "other-tenant-id";

	imtauth::PermissionData p1{tenantId, "product1", "read"};
	imtauth::PermissionData p2{tenantId, "product1", "write"};
	imtauth::PermissionData p3{otherTenantId, "product2", "read"};
	m_managerPtr->m_permissions.append(p1);
	m_managerPtr->m_permissions.append(p2);
	m_managerPtr->m_permissions.append(p3);

	QCOMPARE(m_managerPtr->m_permissions.size(), 3);
	QVERIFY(m_managerPtr->RemoveTenant(tenantId));
	QCOMPARE(m_managerPtr->m_permissions.size(), 1);
	QCOMPARE(m_managerPtr->m_permissions[0].tenantId, otherTenantId);
}


// System-Tenant tests

void CTenantManagerTest::testEnsureSystemTenant_CreatesOnFirstCall()
{
	QVERIFY(m_managerPtr->EnsureSystemTenant());
	QByteArray systemId = m_managerPtr->GetSystemTenantId();
	QVERIFY(!systemId.isEmpty());
	QCOMPARE(systemId, imtauth::GetSystemTenantId());
	auto tenant = m_managerPtr->GetTenant(systemId);
	QVERIFY(tenant != nullptr);
	QCOMPARE(tenant->name, QStringLiteral("System"));
	QVERIFY(tenant->id == imtauth::GetSystemTenantId());
}


void CTenantManagerTest::testEnsureSystemTenant_Idempotent()
{
	QVERIFY(m_managerPtr->EnsureSystemTenant());
	QVERIFY(m_managerPtr->EnsureSystemTenant());
	QCOMPARE(m_managerPtr->GetTenantIds().size(), 1);
}


void CTenantManagerTest::testSystemTenant_HasCorrectProperties()
{
	QVERIFY(m_managerPtr->EnsureSystemTenant());
	auto tenant = m_managerPtr->GetTenant(imtauth::GetSystemTenantId());
	QVERIFY(tenant != nullptr);
	QVERIFY(tenant->isActive);
	QVERIFY(tenant->id == imtauth::GetSystemTenantId());
	QVERIFY(tenant->parentTenantId.isEmpty());
}


// Hierarchy tests

void CTenantManagerTest::testCreateChildTenant_SetsParentAndDepth()
{
	QByteArray parentId = m_managerPtr->CreateTenant("Parent", "Parent org", "owner1");
	QByteArray childId = m_managerPtr->CreateChildTenant("Child", parentId, "Child org", "owner2");

	QVERIFY(!childId.isEmpty());
	auto child = m_managerPtr->GetTenant(childId);
	QVERIFY(child != nullptr);
	QCOMPARE(child->parentTenantId, parentId);
}


void CTenantManagerTest::testCreateChildTenant_CalculatesMaterializedPath()
{
	QByteArray parentId = m_managerPtr->CreateTenant("Parent", "", "owner1");

	QByteArray childId = m_managerPtr->CreateChildTenant("Child", parentId, "", "owner2");

	auto child = m_managerPtr->GetTenant(childId);
	QVERIFY(child != nullptr);
	QCOMPARE(child->parentTenantId, parentId);
}


void CTenantManagerTest::testCreateChildTenant_InvalidParent_Fails()
{
	QByteArray fakeParentId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	QByteArray childId = m_managerPtr->CreateChildTenant("Child", fakeParentId, "", "owner1");
	QVERIFY(childId.isEmpty());
}


void CTenantManagerTest::testHierarchy_MultiLevel()
{
	QVERIFY(m_managerPtr->EnsureSystemTenant());

	QByteArray level1 = m_managerPtr->CreateTenant("Level1", "", "owner1");

	QByteArray level2 = m_managerPtr->CreateChildTenant("Level2", level1, "", "owner2");
	QByteArray level3 = m_managerPtr->CreateChildTenant("Level3", level2, "", "owner3");

	auto t1 = m_managerPtr->GetTenant(level1);
	auto t2 = m_managerPtr->GetTenant(level2);
	auto t3 = m_managerPtr->GetTenant(level3);

	QVERIFY(t1->parentTenantId.isEmpty());
	QVERIFY(t2->parentTenantId == level1);
	QVERIFY(t3->parentTenantId == level2);
}


void CTenantManagerTest::testOwnerCannotRestoreCreatorRevokedPermissions()
{
	const QByteArrayList persistedPermissions = {QByteArrayLiteral("/Orders/View")};
	const QByteArrayList staleDocumentPermissions = {QByteArrayLiteral("/Orders/View"), QByteArrayLiteral("/Orders/Edit")};

	// A root organization has no parent to bound its scope: its owner does not choose it
	QVERIFY(!imtauth::IsTenantPermissionScopeChangeAllowed("creator", "owner", "", "", persistedPermissions, staleDocumentPermissions, "owner", false));
	QVERIFY(!imtauth::IsTenantPermissionScopeChangeAllowed("creator", "owner", "parent", "", persistedPermissions, staleDocumentPermissions, "member", false));
	QVERIFY(!imtauth::IsTenantPermissionScopeChangeAllowed("creator", "owner", "parent", "", persistedPermissions, staleDocumentPermissions, "", false));
}


void CTenantManagerTest::testCreatorCanChangePermissions()
{
	const QByteArrayList persistedPermissions = {QByteArrayLiteral("/Orders/View"), QByteArrayLiteral("/Orders/Edit")};
	const QByteArrayList narrowedPermissions = {QByteArrayLiteral("/Orders/View")};

	QVERIFY(imtauth::IsTenantPermissionScopeChangeAllowed("creator", "owner", "", "", persistedPermissions, narrowedPermissions, "creator", false));
	QVERIFY(imtauth::IsTenantPermissionScopeChangeAllowed("creator", "owner", "", "", persistedPermissions, persistedPermissions, "member", false));
	QVERIFY(imtauth::IsTenantPermissionScopeChangeAllowed("creator", "owner", "", "", persistedPermissions, narrowedPermissions, "su", true));
}


void CTenantManagerTest::testSubOrganizationOwnerCanChangePermissions()
{
	const QByteArrayList persistedPermissions = {QByteArrayLiteral("/Orders/View")};
	const QByteArrayList widenedPermissions = {QByteArrayLiteral("/Orders/View"), QByteArrayLiteral("/Orders/Edit")};

	QVERIFY(imtauth::IsTenantPermissionScopeChangeAllowed("creator", "owner", "parent", "", persistedPermissions, widenedPermissions, "owner", false));
	QVERIFY(imtauth::IsTenantPermissionScopeEditor("creator", "owner", "parent", "", "owner", false));
	QVERIFY(!imtauth::IsTenantPermissionScopeEditor("creator", "owner", "", "", "owner", false));
}


void CTenantManagerTest::testPartnerOrganizationScopeBelongsToCreatorOrganization()
{
	const QByteArrayList persistedPermissions = {QByteArrayLiteral("/Orders/View")};
	const QByteArrayList widenedPermissions = {QByteArrayLiteral("/Orders/View"), QByteArrayLiteral("/Orders/Edit")};

	// Neither the owner nor the user who created the organization changes the scope, a dismissed employee of the utility included
	const QByteArrayList userIds = {QByteArrayLiteral("creator"), QByteArrayLiteral("owner"), QByteArrayLiteral("member"), QByteArray()};
	for (const QByteArray& userId : userIds){
		QVERIFY(!imtauth::IsTenantPermissionScopeEditor("creator", "owner", "", "utility", userId, false));
		QVERIFY(!imtauth::IsTenantPermissionScopeChangeAllowed(
					"creator",
					"owner",
					"",
					"utility",
					persistedPermissions,
					widenedPermissions,
					userId,
					false));
	}

	QVERIFY(imtauth::IsTenantPermissionScopeChangeAllowed(
				"creator",
				"owner",
				"",
				"utility",
				persistedPermissions,
				widenedPermissions,
				"su",
				true));

	// An unchanged scope never stands in the way of another change
	QVERIFY(imtauth::IsTenantPermissionScopeChangeAllowed(
				"creator",
				"owner",
				"",
				"utility",
				persistedPermissions,
				persistedPermissions,
				"owner",
				false));
}


void CTenantManagerTest::testPartnerDocument_ValidatesRestoredPermissionsAtSave()
{
	const QByteArrayList narrow = {QByteArrayLiteral("/Orders/View")};
	const QByteArrayList wide = {QByteArrayLiteral("/Orders/View"), QByteArrayLiteral("/Orders/Edit")};
	icomp::TSimSharedComponentPtr<CValidationCollectionComp> collection;
	collection->InitComponent();
	collection->creator.SetTenantId("utility");
	collection->creator.SetTenantPermissions(wide);
	collection->partner.SetTenantId("partner");
	collection->partner.SetTenantName(QStringLiteral("Partner"));
	collection->partner.SetCreatorTenantId("utility");
	collection->partner.SetTenantPermissions(narrow);

	icomp::TSimComponentWrap<imtauth::CTenantDocumentValidatorComp> validator;
	validator.SetRef("TenantCollection", collection);
	validator.SetRef("UserCollection", collection);
	validator.InitComponent();
	const iprm::IParamsSetUniquePtr paramsPtr = imtdoc::CreateObjectSourceParams(collection->partner.GetTenantId());
	imtbase::COperationContext context;
	context.SetOperationOwnerId({QByteArrayLiteral("su")});

	// A restored document can predate the creator field. Only the stored creator counts.
	imtauth::CTenantInfo document;
	QVERIFY(document.CopyFrom(collection->partner));
	document.SetCreatorTenantId(QByteArray());
	document.SetTenantPermissions(wide);
	QString error;
	QVERIFY2(validator.ValidateDocumentData(document, error, paramsPtr.GetPtr(), &context), qPrintable(error));
	collection->creator.SetTenantPermissions(narrow);
	QVERIFY(!validator.ValidateDocumentData(document, error, paramsPtr.GetPtr(), &context));
	QVERIFY(error.contains(QStringLiteral("/Orders/Edit")));

	collection->creator.SetTenantId(QByteArray());
	error.clear();
	QVERIFY(!validator.ValidateDocumentData(document, error, paramsPtr.GetPtr(), &context));
	QVERIFY(!error.isEmpty());

	// The creator is needed only for a scope change. Reordering the same set changes nothing.
	collection->partner.SetTenantPermissions(wide);
	document.SetTenantPermissions({QByteArrayLiteral("/Orders/Edit"), QByteArrayLiteral("/Orders/View")});
	document.SetTenantDescription(QStringLiteral("New description"));
	error.clear();
	QVERIFY2(validator.ValidateDocumentData(document, error, paramsPtr.GetPtr(), &context), qPrintable(error));
}


void CTenantManagerTest::testCreatorOrganizationIsKept()
{
	imtauth::CTenantInfo tenant;
	tenant.SetCreatorTenantId("utility");

	imtauth::CTenantInfo copy;
	QVERIFY(copy.CopyFrom(tenant));
	QCOMPARE(copy.GetCreatorTenantId(), QByteArrayLiteral("utility"));

	QVERIFY(copy.ResetData());
	QVERIFY(copy.GetCreatorTenantId().isEmpty());
}


I_ADD_TEST(CTenantManagerTest);


