// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	UserUpdate of CUserCollectionControllerComp: within an organization only the roles and the groups of it are edited, as
	its user editor shows only these; the roles and the groups given outside of it stay. A user saved without roles keeps
	the direct permissions of the product.
	Only the superuser gives a role or a group from outside of the organization, by UserAdd as by UserUpdate: it acts where
	the scope of the organization does not.
	UserAdd: a user created in an organization becomes its member unless the request says otherwise; a user without the
	membership gets only what the caller holds in the organization. The request may require a new password at the first sign-in.
*/
class CUserCollectionControllerTest: public QObject
{
	Q_OBJECT

private slots:
	void testUpdateInOrganization_KeepsTheRolesOutsideOfIt();
	void testUpdateInOrganization_KeepsTheGroupsOutsideOfIt();
	void testUpdateInOrganization_GivesNothingFromOutsideOfIt();
	void testUpdateWithoutRoles_KeepsTheDirectPermissions();
	void testUpdateInPersonalSpace_SetsAllRoles();
	void testSavedDocumentOutsideOfOrganizations_KeepsTheAssignmentsOfOrganizations();
	void testAccountChangeInOrganization_data();
	void testAccountChangeInOrganization();
	void testAccountChangeInOrganization_AcceptsRolesOfEveryUser();
	void testAccountChangeInOrganization_RefusesWithoutBindings();
	void testAdd_MakesTheUserAMember();
	void testAdd_GivesNothingFromOutsideOfTheOrganization();
	void testAddWithoutMembership_LeavesTheUserOutside();
	void testAddWithoutMembership_GivesOnlyWhatTheCallerHolds();
	void testAddWithoutMembership_RefusesAnUnreadableGroup();
	void testAddWithoutMembership_AGroupGivesOnlyWhatTheCallerHoldsInEveryProduct();
	void testAddWithoutMembership_ChecksCurrentProductAndIncompleteReads();
	void testAdd_RequiresANewPasswordAtTheFirstSignIn();
	void testAdd_PolicyMakesThePasswordTemporary();
	void testAdd_TellsThatAnotherRequestTookTheLogin();
	void testAdd_KeepsTheErrorOfAnotherFailure();
};


