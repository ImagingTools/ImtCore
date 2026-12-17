// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CProfileControllerTest.h"


// ACF includes
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauthgql/CProfileControllerComp.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Profile.h>


namespace
{


using OrganizationList = imtsdl::TElementList<sdl::V1_0::imtauth::CProfileTenantInfo>;


OrganizationList MakeOrganizations(const QList<QPair<QByteArray, QString>>& organizations)
{
	OrganizationList list;
	for (const QPair<QByteArray, QString>& organization : organizations){
		sdl::V1_0::imtauth::CProfileTenantInfo info;
		info.id = organization.first;
		info.name = organization.second;
		list << info;
	}

	return list;
}


QByteArrayList Ids(const OrganizationList& list)
{
	QByteArrayList ids;
	for (const istd::TNullableValue<sdl::V1_0::imtauth::CProfileTenantInfo>& organization : list){
		ids << *organization->id;
	}

	return ids;
}


OrganizationList SomeOrganizations()
{
	return MakeOrganizations({
				{"delta", "Delta"},
				{"alpha", "alpha"},
				{"gamma", "Gamma Lab"},
				{"beta", "Beta Lab"},
				{"epsilon", "Epsilon"}});
}


} // namespace


void CProfileControllerTest::testSelectOrganizations_CurrentFirstThenByName()
{
	OrganizationList list = SomeOrganizations();
	QCOMPARE(imtauthgql::CProfileControllerComp::SelectOrganizations(list, QString(), "gamma", 0, 0), 5);
	QCOMPARE(Ids(list), QByteArrayList({"gamma", "alpha", "beta", "delta", "epsilon"}));

	list = SomeOrganizations();
	QCOMPARE(imtauthgql::CProfileControllerComp::SelectOrganizations(list, QString(), QByteArray(), 0, 0), 5);
	QCOMPARE(Ids(list), QByteArrayList({"alpha", "beta", "delta", "epsilon", "gamma"}));

	list = SomeOrganizations();
	imtauthgql::CProfileControllerComp::SelectOrganizations(list, QString(), "unknown", 0, 0);
	QCOMPARE(Ids(list), QByteArrayList({"alpha", "beta", "delta", "epsilon", "gamma"}));
}


void CProfileControllerTest::testSelectOrganizations_ByPartOfTheName()
{
	OrganizationList list = SomeOrganizations();
	QCOMPARE(imtauthgql::CProfileControllerComp::SelectOrganizations(list, QStringLiteral(" lab "), "delta", 0, 0), 2);
	QCOMPARE(Ids(list), QByteArrayList({"beta", "gamma"}));

	// The current one comes first only when its name matches
	list = SomeOrganizations();
	QCOMPARE(imtauthgql::CProfileControllerComp::SelectOrganizations(list, QStringLiteral("LAB"), "gamma", 0, 0), 2);
	QCOMPARE(Ids(list), QByteArrayList({"gamma", "beta"}));

	list = SomeOrganizations();
	QCOMPARE(imtauthgql::CProfileControllerComp::SelectOrganizations(list, QStringLiteral("nothing"), "gamma", 0, 0), 0);
	QVERIFY(list.isEmpty());
}


void CProfileControllerTest::testSelectOrganizations_APage()
{
	OrganizationList list = SomeOrganizations();
	QCOMPARE(imtauthgql::CProfileControllerComp::SelectOrganizations(list, QString(), QByteArray(), 1, 2), 5);
	QCOMPARE(Ids(list), QByteArrayList({"beta", "delta"}));

	list = SomeOrganizations();
	QCOMPARE(imtauthgql::CProfileControllerComp::SelectOrganizations(list, QString(), QByteArray(), 4, 10), 5);
	QCOMPARE(Ids(list), QByteArrayList({"gamma"}));

	list = SomeOrganizations();
	QCOMPARE(imtauthgql::CProfileControllerComp::SelectOrganizations(list, QString(), QByteArray(), 7, 2), 5);
	QVERIFY(list.isEmpty());

	list = SomeOrganizations();
	QCOMPARE(imtauthgql::CProfileControllerComp::SelectOrganizations(list, QString(), QByteArray(), -3, 1), 5);
	QCOMPARE(Ids(list), QByteArrayList({"alpha"}));
}


void CProfileControllerTest::testSelectOrganizations_WithoutACountAllToTheEnd()
{
	OrganizationList list = SomeOrganizations();
	QCOMPARE(imtauthgql::CProfileControllerComp::SelectOrganizations(list, QString(), QByteArray(), 2, 0), 5);
	QCOMPARE(Ids(list), QByteArrayList({"delta", "epsilon", "gamma"}));

	list = SomeOrganizations();
	QCOMPARE(imtauthgql::CProfileControllerComp::SelectOrganizations(list, QString(), QByteArray(), 2, -1), 5);
	QCOMPARE(Ids(list), QByteArrayList({"delta", "epsilon", "gamma"}));
}


I_ADD_TEST(CProfileControllerTest);


