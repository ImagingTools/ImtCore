// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CTenantDbDelegateTest.h"


// ACF includes
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CTenantInfo.h>
#include <imtbase/CObjectCollection.h>


// private slots

void CTenantDbDelegateTest::init()
{
	m_delegatePtr = std::make_unique<DelegateComp>();
	m_delegatePtr->SetIdAttr(QByteArrayLiteral("TableName"), QByteArrayLiteral("Tenants"));
	m_delegatePtr->SetIdAttr(QByteArrayLiteral("ObjectIdColumn"), QByteArrayLiteral("Id"));
	m_delegatePtr->SetIdAttr(QByteArrayLiteral("PermissionsTableName"), QByteArrayLiteral("TenantPermissions"));
	m_delegatePtr->InitComponent();
}


void CTenantDbDelegateTest::cleanup()
{
	m_delegatePtr.reset();
}


void CTenantDbDelegateTest::NewOrganizationStoresCreatorOrganizationTest()
{
	imtauth::CTenantInfo tenant;
	tenant.SetTenantName(QStringLiteral("Supplier"));
	tenant.SetParentTenantId(QByteArrayLiteral("Parent"));
	tenant.SetCreatorTenantId(QByteArrayLiteral("Utility"));

	const QString query = m_delegatePtr->CreateNewObjectQuery(
				QByteArrayLiteral("Tenant"),
				QByteArrayLiteral("Supplier"),
				QString(),
				QString(),
				&tenant,
				nullptr).query;

	QVERIFY(query.startsWith(QStringLiteral(R"(INSERT INTO "Tenants_ReservedIds" ("Id") VALUES ('supplier');)")));
	QVERIFY(query.contains(QStringLiteral(R"("ParentTenantId", "CreatorTenantId"))")));
	QVERIFY(query.contains(QStringLiteral("'Parent', 'Utility');")));
}


void CTenantDbDelegateTest::ChangeOfOrganizationLeavesCreatorOrganizationTest()
{
	imtauth::CTenantInfo tenant;
	tenant.SetTenantName(QStringLiteral("Supplier"));
	tenant.SetCreatorTenantId(QByteArrayLiteral("Another"));

	const imtbase::CObjectCollection collection;
	const QString query = m_delegatePtr->CreateUpdateObjectQuery(
				collection,
				QByteArrayLiteral("Supplier"),
				tenant,
				nullptr);

	QVERIFY(query.contains(QStringLiteral(R"(UPDATE "Tenants")")));
	QVERIFY(!query.contains(QStringLiteral("CreatorTenantId")));
}


void CTenantDbDelegateTest::DeletionReservesPreviousIdsTest()
{
	const imtbase::CObjectCollection collection;
	const QByteArray query = m_delegatePtr->CreateDeleteObjectsQuery(collection, {"Alpha", "Beta"}, nullptr);

	QVERIFY(query.startsWith(R"(INSERT INTO "Tenants_ReservedIds" ("Id") SELECT LOWER(CAST("Id" AS TEXT)) FROM "Tenants")"));
	QVERIFY(query.contains(R"(ON CONFLICT ("Id") DO NOTHING;)"));
	QVERIFY(query.contains(R"(DELETE FROM "Tenants" WHERE "Id" IN)"));
}


I_ADD_TEST(CTenantDbDelegateTest);

