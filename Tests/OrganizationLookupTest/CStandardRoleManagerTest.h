// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Tests of the standard roles: what a new organization, a new member and a clean installation get from the published templates.
*/
class CStandardRoleManagerTest: public QObject
{
	Q_OBJECT

private slots:
	void testSetUpOrganization_CreatesTheRolesOfTheProduct();
	void testSetUpOrganization_ProductWithoutTemplatesCreatesNothing();
	void testSetUpOrganization_ChosenPermissionsLimitTheRoles();
	void testSetUpOrganization_ParentLimitsThePermissions();
	void testSetUpOrganization_RemovedRoleDoesNotComeBack();
	void testSetUpOrganization_IgnoresPermissionsTheProductMayNotGive();
	void testNewMember_GetsTheDefaultRole();
	void testNewMember_KeepsTheRolesGivenBefore();
	void testNewMember_UnreadableBindingsAddNothing();
	void testNewMember_OwnerGetsNoRole();
	void testNewMember_RemovedDefaultRoleIsNotGiven();
	void testRootOrganization_IsCreatedOnACleanInstallation();
	void testRootOrganization_IsNotCreatedBesidesAnother();
	void testRootOrganization_UnreadStorageCreatesNothing();
	void testRootOrganization_NeedsTheSuperuser();
	void testRootOrganization_RemovedOneDoesNotComeBack();
};


