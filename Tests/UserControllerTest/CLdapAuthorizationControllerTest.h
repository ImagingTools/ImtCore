// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	The lookups of a sign-in by CLdapAuthorizationControllerComp: they read only the matching users and roles, and nothing by the SID
	before the password is checked.
*/
class CLdapAuthorizationControllerTest: public QObject
{
	Q_OBJECT

private slots:
	void testUserBySid_LoadsOnlyTheUser();
	void testUserBySid_CollectionWithoutFilters_FindsTheRightOne();
	void testUserBySid_ReportsAFailedRead();
	void testExistingRole_LoadsOnlyTheRoleOfTheProductAndType();
	void testExistingRole_CollectionWithoutFilters_FindsTheRightOne();

	// They need an account that the directory of this computer knows
	void testAuthorization_WrongPasswordLoadsNoUsers();
	void testAuthorization_RightPasswordFindsTheUserBySid();
	void testAuthorization_UnreadUsersRefuseTheSignIn();
	void testAuthorization_NewUserWithoutDefaultRoleGetsItLater();
	void testAuthorization_StoredEmptyRoleIsReplaced();
	void testAuthorization_StoredEmptyRoleIsRemovedNextToOthers();
};
