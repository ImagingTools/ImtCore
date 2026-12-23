// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	The selection of the documents other organizations shared under their contracts, and the removal of a set of the
	documents of an organization and the selection of the documents it takes, in a real database:
	SQLite in memory, and PostgreSQL when TEST_PG_HOST is set (TEST_PG_PORT, TEST_PG_USER, TEST_PG_PASSWORD,
	TEST_PG_DATABASE, which must end with "_test").
	The table of the shares has the shape the migration of a product gives it.
*/
class CDocumentShareSqlTest: public QObject
{
	Q_OBJECT

private slots:
	void initTestCase_data();
	void init();
	void cleanup();

	void testLastConnectionsMigration();
	void testDocumentWriteConflicts();
	void testCrossTableTransactionConflicts();
	void testDocumentIndexes_RepairAndProtectTheTable();
	void testDocumentIndexes_KeepMigrationTransaction();
	void testDocumentIndexes_DelegateLeavesAnOpenTransactionAlone();
	void testEngine_RefusedCommitEndsTheTransaction();
	void testDocumentIndexes_RollBackTheRepairWhenTheIndexFails();
	void testDocumentIndexes_LongTableName();
	void testTable_OneShareUnderEachContract();
	void testIncomingFilter_SelectsTheSharesOfTheContractsInForce();
	void testIncomingFilter_FollowsTheDistribution();
	void testIncomingFilter_FollowsTheDecisionForTheContract();
	void testIncomingFilter_SkipsDeclinedExpiredAndLowLevels();
	void testIncomingFilter_ExcludesDocumentsMovedFromTheOwner();
	void testIncomingFilter_SelectsTheDocumentsOfTheUsersOfAContractWithPeople();
	void testIncomingFilter_DocumentsOfTheUsersFollowTheDecisionForTheContract();
	void testOutgoingFilter_SelectsTheDocumentsTheUserGave();
	void testSetRemoval_TakesTheDocumentsOfTheOrganizationOnly();
	void testSetRemoval_AppliesTheSelectionWithinTheOrganization();
	void testSetRemoval_AppliesTheDocumentFilter();
	void testSetRemoval_RefusesFiltersWithoutConditions();
	void testSetRemoval_TakesTheCheckedDocumentsOnly();
	void testSetRemoval_KeepsTheSharingScopeOfTheList();
	void testSetSelection_GivesTheDocumentsTheRemovalTakes();
	void testSetSelection_RefusesFiltersWithoutConditions();
	void testSetSelection_ParameterAloneGivesAllDocumentsOfTheState();
	void testShareList_SelectsTheSharesOfTheDirection();
	void testShareList_GivesThePagesOfTheNewestFirst();
	void testShareList_SearchesTheDocumentAndTheOtherOrganization();
	void testShareList_GivesNothingOfAllOrganizations();
	void testTransfer_ReadsTheSpaceOfTheSystemDocuments();
	void testTransfer_UnknownKindOfSpaceTellsNoSpace();
	void testSystemDocuments_EverySpaceListsThem();
	void testSystemDocuments_OnlyTheSuperuserChangesThem();
	void testSystemDocuments_TheRemovedOnesAreSeenByTheSuperuserOnly();
	void testSystemDocuments_TheRestoredOnesStaySystemDocuments();
	void testSystemDocuments_SetRemovalKeepsTheBinding();
	void testSystemDocuments_ListWithoutSharesLooksUpNoShares();
	void testTransfer_TellsTheChangeOfTheSystemDocuments();
	void testSystemDocuments_TheSuperuserOutsideOfOrganizationsListsThem();
};
