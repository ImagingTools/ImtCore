// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	The contracts in a real database, as the delegate of their collection writes and selects them: the index of the
	permissions they give, the page of a list of an organization or of a member, the index of an older database, and the
	candidates for the parties of a new contract read from the indexes of the connections and of the parties; the
	members and the pending invitations of an organization in pages; the connection codes, requests and connections of
	the organizations.
	SQLite in memory, and PostgreSQL when TEST_PG_HOST is set (TEST_PG_PORT, TEST_PG_USER, TEST_PG_PASSWORD,
	TEST_PG_DATABASE, which must end with "_test").
*/
class CContractSqlTest: public QObject
{
	Q_OBJECT

private slots:
	void initTestCase_data();
	void init();
	void cleanup();

	void testAllocationIndex_FollowsTheContract();
	void testGranteeFilter_SelectsTheContractsGivingToTheGrantees();
	void testGranteeFilter_RefusesAGrantorAlone();
	void testListFilter_DraftOnlyForItsInitiator();
	void testListFilter_ConcludedInternalContractsOfTheGroups();
	void testListFilter_NothingToSeeIsNothing();
	void testListFilter_TextIgnoresCaseAndWildcards();
	void testListFilter_SentOnlyWithoutTheExcludedContract();
	void testListPages_StableOrderAndCount();
	void testAllocationIndex_FilledForAnOlderDatabase();
	void testStateSchedule_FilledForAnOlderDatabase();
	void testPartyCandidates_TheAddressBookAndTheConcludedContracts();
	void testPartyCandidates_PortionsByName();
	void testPartyCandidates_SearchesTheNameAsText();
	void testPartyCandidates_WithoutTheChosenParties();
	void testListFilter_WithACounterparty();
	void testCounterparties_TheOtherOrganizationsOfTheContracts();
	void testCounterparties_PortionsSearchAndActiveOnly();
	void testOrganizationMembers_MembersAndPendingInvitations();
	void testOrganizationMembers_PortionsInTheOrder();
	void testOrganizationMembers_SearchesTheNameAsText();
	void testOrganizationMembers_OnlyMembersOrOnlyTheChosenUsers();
	void testOrganizationMembers_NoOrganizationNoPeople();
	void testOrganizationMembers_SqliteTablesAreIndexed();
	void testTenantPermissions_FailedReadIsNotAnEmptyList();
	void testRemovedTenant_ItsIdIsKnown();
	void testExternalUsers_CreatedByTheOrganization();
	void testAddressBook_RequestsThenPartners();
	void testAddressBook_PortionsSearchAndChosenPartners();
	void testConnectionManager_TheCodeOfAnOrganization();
	void testConnectionManager_TheCodesSwitchedOffForTheInstallation();
	void testConnectionManager_ARequestIsMadeOrRefused();
	void testConnectionManager_AnotherServerAsksAtTheSameTime();
	void testConnectionManager_PendingDuplicatesOfAnOlderDatabase();
	void testConnectionManager_ARequestIsAnsweredOnceByTheRightSide();
	void testConnectionManager_AnotherAnswerComesDuringTheApproval();
	void testConnectionManager_TheConnectionsOfAnOrganization();
	void testContractAudience_OnlyTheUsersOfTheOrganization();
	void testContractAudience_PagesCountsAndAnswers();
	void testContractAudience_RemovedAndAddedAgain();
	void testContractAudience_FailedChangeNamesNobody_data();
	void testContractAudience_FailedChangeNamesNobody();
	void testContractAudience_BoundUsersAndRevisions();
	void testContractAudience_RemovedWithItsContract();
	void testContractAudience_CandidatesAndTheUsersOfAContract();
	void testListFilter_ContractsAddressingTheUser();
	void testAudienceFilter_TheConcludedContractsWithAList();
	void testOfferingUsersFilter_OnlyTheContractsThatCanConcernThem();
	void testEndedOffersFilter_TheEndedContractsAskingTheUsers();
	void testLastNumber_ReadFromTheIndex();
	void testUserContracts_FromEveryOrganization();
	void testUserContracts_OnlyAskedAnswersAndTheStateOfNow();
	void testUserConnections_RequestsInBothDirections();
	void testUserConnections_AnInvitationFindsItsUserLater();
	void testUserConnections_ConnectionsOfBothSides();
	void testContractAudience_ConnectedUsersMayBeAdded();
	void testContractProposals_StoredListedAndClosed();

	// Tables made by older versions
	void testOldTables_MembersKeepTheRightsOfTheirRoles();
	void testOldTables_InvitationsLoseTheirRole();
	void testOldTables_OrganizationsGetTheirColumns();
	void testOldTables_OAuthRecordsGetTheIndexedColumns();
	void testOldTables_BindingsWithUuids();
	void testGroupMembers_PagesCountsAndAnswers();
	void testGroupMembers_QueriesDoNotGrowWithTheUsers();
	void testJournal_PagesPrivacyKindsAndAnOlderDatabase();
	void testContracts_ReadByTheirIdsInPortions();
	void testCommonContract_SelectedByBothPartiesAndTheState();
	void testEndingContracts_PortionsAfterACursor();
	void testTimeChanges_StartsEndsAndAllocations();
	void testFrameworkIds_SelectTheContractsUnderIt();
	void testBindings_FoundForManyEntitiesAtOnce();
	void testTagUsages_CountedForAllTagsAtOnce();
	void testDates_EmptyReadAsBeforeAndValuesUnchanged();
	void testBenchmark_LargeData();
};


