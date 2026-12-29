// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	UpdateTenant of CTenantManagerControllerComp: every field needs its own right, the owner is changed as by
	TransferTenantOwnership, and a refused request changes nothing.
*/
class CTenantUpdateControllerTest: public QObject
{
	Q_OBJECT

private slots:
	void testName_NeedsItsOwnRight();
	void testDescription_NeedsItsOwnRight();
	void testEditRights_ChangeNeitherOwnerNorMembers_data();
	void testEditRights_ChangeNeitherOwnerNorMembers();
	void testMembers_InviteAndExcludeAreSeparate();
	void testMembers_AMemberLeaves();
	void testMembers_LeavingAllowsNothingElse();
	void testMembers_UnknownUserChangesNothing();
	void testMembers_FailedAdditionIsReported();
	void testOwner_ChangedByTheOwnerAndTheSuperuserOnly();
	void testPermissions_WithoutCreatorBySuperuserOnly();
	void testDocument_StoredOrganizationKeepsItsCreatorAndOwner();
	void testDocument_IconNeedsTheRightOfTheName();
	void testDocument_IconIsCutRemovedAndRefused();
	void testDocument_NewOrganizationTakesItsIcon();
	void testDocument_IconPreviewStoresNothing();
	void testUnchangedFields_NeedNoRight();
	void testMissingInput_IsRefused_data();
	void testMissingInput_IsRefused();
	void testOutsiders_AreRefused();
	void testUnreadMembers_ChangeNothing();
};


