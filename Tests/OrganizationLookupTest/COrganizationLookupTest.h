// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	The organization lookups of the real managers: they must read only the documents related to the asked user or organization
	(a lookup over every organization made sign-in take minutes with a thousand organizations),
	and stay correct over a collection that ignores the filters.
*/
class COrganizationLookupTest: public QObject
{
	Q_OBJECT

private slots:
	void testContracts_ProductIsFixedByActor();
	void testContracts_ForeignProductCommandsAreUnavailable();
	void testContracts_SelectionAndCacheAreProductScoped();
	void testContracts_ListShowsOnlyTheContractsOfTheOrganization();
	void testContracts_TheCachesKeepTheirSize();
	void testContracts_TheCachesAreBounded();
	void testContracts_AnAnswerIsLookedForByItsUser();
	void testContracts_PermissionsMustBelongToProduct();
	void testContracts_DocumentDistributionOfAParty();
	void testContracts_TemplateGivenToManyFollowsTheRole();
	void testContracts_TemplateIsGivenOnSigning();
	void testContracts_TemplateGivesTheRolesOfTheOrganization();
	void testContracts_ProductWithoutPublishedPermissionsIsTold();
	void testContracts_TemplateFollowsTheRolesOfTheOrganization();
	void testContracts_TemplateFollowsTheFrameworkFirst();
	void testContracts_ContractEndsWithItsFramework();
	void testContracts_RevokedFrameworkEndAfterRestart();
	void testContracts_OwnNoticeOutlivesTheFrameworkNotice();
	void testContracts_TimeChangesAreNotAnnouncedTwice();
	void testContracts_TemplateFollowsThePermissionsOfTheOrganization();
	void testContracts_SystemRoleHasTheTemplateOfEachOrganization();
	void testContracts_SystemTypeTakesTheRolesOfTheOrganization();
	// Contracts with people
	void testContracts_UserListIsAPartyOfTheInitiator();
	void testContracts_UserListChangesAreJournaled();
	void testContracts_RemovedDraftTakesItsUserList();
	void testContracts_UserListIsOfferedTheTerms();
	void testContracts_EntryOfTheListNeedsItsOwnAcceptance();
	void testContracts_UserOfTheListAnswersFromAnywhere();
	void testContracts_UserAddedAgainAnswersAgain();
	void testContracts_RemovingFromTheListKeepsTheAnswersOfOthers();
	void testContracts_UsersRemovedBeforeAFailureAreJournaled();
	void testContracts_AUserOfTheListWhoAcceptsIsConnected();
	// Organizations of partners
	void testPartners_SetUpWithTheContractInForce();
	void testPartners_ARepeatedRequestMakesNothingNew();
	void testPartners_OneIdentityAndOneSignedInsert();
	void testPartners_DeletedCreatorIdCannotBeReused();
	void testPartners_ARegularAgreementIsNotTheSetupContract();
	void testPartners_ALaterContractReplacesTheSetupContractThatIsOver();
	void testPartners_PartialScopeChangeIsLoggedOnce();
	void testPartners_ARepeatCompletesAnInterruptedSetup();
	void testPartners_ARepeatDuringTheFirstRequestWaitsForIt();
	void testPartners_AnOfferThePartnerRefusedIsNotSignedForIt();
	void testPartners_AnUncertainContractReadPreventsRollback();
	void testPartners_AFailedRollbackSaysHowToGoOn();
	void testPartners_NothingBeyondTheScopeOfTheCreatorOrganization();
	void testPartners_TheScopeIsChangedFromTheCreatorOrganizationOnly();
	void testPartners_ThePersonNeedsBothRightsToTheContracts();
	void testPartners_NoOrganizationIsLeftWithoutTheContract();
	// Proposals
	void testProposals_AUserProposesToAnOrganizationThatKnowsIt();
	void testProposals_TheOrganizationAcceptsADraftOfAContractWithPeople();
	void testProposals_DeclinedByTheOrganizationOrWithdrawnByTheUser();
	void testDelegatedAccess_TheListGivesThePermissionsOfTheContract();
	void testNotifications_TheListReceivesTheOffers();
	void testNotifications_TheListLearnsTheNoticeAndItsRevocation();
	void testContracts_UserContractsComeWithTheGroupsOfTheUser();
	// Memberships
	void testFindMembership_LoadsOnlyTheCandidate();
	void testFindMembership_CollectionWithoutFilters_FindsTheRightOne();
	void testFindMembership_NonUuidIds_MatchNothing();
	void testGetMembershipsByUser_ReturnsOnlyTheUsers();
	void testGetMembershipsByUser_WrongCandidateTypeIsReadFailure();
	void testGetMembershipsByTenant_ReturnsOnlyTheTenants();
	void testIsMember_InactiveMembershipIsNoMember();
	void testContractGroups_ReadSharedAncestorsOnce();

	// Organizations
	void testOwnedOrCreated_ReturnsOwnedAndCreatedOnly();
	void testOwnedOrCreated_CollectionWithoutFilters_ReturnsOwnedAndCreatedOnly();
	void testOwnedOrCreated_InvalidUserId_ReturnsNothing();
	void testChildTenantIds_ReturnsDirectChildrenOnly();
	void testFindTenantIdsByName_IgnoresCaseAndSpacesNotParts();
	void testFindTenantIdsByName_SemicolonAndBackslashStayOutOfTheSelection();
	void testChildTenantIds_ReportsAFailedRead();
	void testOwnedOrCreated_ReportsAFailedRead();
	void testUserOrganizations_AnInactiveOneForThoseWhoActivateIt();
	void testRemoveMembership_RefusedWhenItCannotBeRead();
	void testRemoveMembership_TakesTheRolesAndGroupsOfTheOrganization();
	void testRemoveTenant_TheMembersAreToldTheirMembershipEnded();
	void testUpdateTenant_ANewNameIsTold();
	void testRemoveVerificationData_UnreadableCodeIsRemovedAnyway();
	void testConsumeVerification_OnlyOneConcurrentCallerSucceeds();
	void testRevokeInvitationsSentBy_ReportsAnUnreadInvitation();
	void testCreateInvitation_ClosesTheExpiredOne();
	void testCreateInvitation_RefusesWhatItCannotRead();
	void testExpiredInvitation_IsNeitherResentNorRevoked();
	void testShareDocument_RefusesUnreadRelationships();
	void testShareDocument_RefusesAnUnreadShareOfTheDocument();
	void testShareDocument_BindsTheShareMadeBeforeTheContracts();
	void testShareDocument_RefusesAContractNotAllowingToShare();
	void testShareDocument_KeepsTheRefusalOfTheTarget();
	void testShareDocument_RefusesAnOrganizationTheUserMayNotKnow();
	void testGetEffectiveAccessLevel_HighestOfTheEffectiveShares();
	void testGetEffectiveAccessLevel_FollowsTheDistribution();
	void testGetEffectiveShareKeys_ChangeOfTheManagerReadsThemAgain();
	void testGetEffectiveShareKeys_UnreadShareIsBoundLater();
	void testUpdateShares_ChangesTheTermsOfTheOwnerOnly();
	void testIsShareEffective_ForBothOrganizations();
	void testShareDocument_NewShareFollowsTheDecisionForTheContract();
	void testGetEffectiveAccessLevel_FollowsTheDecisionForTheContract();

	// Invitations
	void testRevokeInvitationsSentBy_RevokesOnlyPendingInvitationsOfTheInviter();
	void testGetInvitationsByUser_LoadsOnlyTheUsers();

	// Document shares
	void testRemoveUnrelatedShares_BindsTheSharesMadeBeforeTheContracts();
	void testRemoveUnrelatedShares_UnreadableRelationshipsRemoveNothing();
	void testGetEffectiveShareKeys_FailedRemovalIsTriedAgain();
	void testRemoveUnrelatedShares_CollectionWithoutFilters_KeepsSharesOfOtherTenants();
	void testRemoveUnrelatedShares_KeepsTheSharesOfAContractThatEnded();
	void testGetEffectiveShareKeys_TellsEveryContractInForce();
	void testShareDocument_SharesUnderEachContract();
	void testRemoveUnrelatedShares_KeepsTheSharesOfARelationshipOutsideItsValidity();
	void testShareDocument_RefusesAPartnerWithoutAContractInForce();
	void testRemoveUnrelatedShares_ReadsTheRelationshipsEachTime();
	void testRemoveUnrelatedShares_ReadsTheRelationshipsAgainAfterThePeriod();

	// Personal access tokens
	void testValidateToken_LoadsOnlyTheToken();
	void testGetTokenIds_LoadsOnlyTheUsers();

	// Verification codes
	void testVerifyUser_RightCodeAfterSomeWrongOnes();
	void testVerifyUser_TooManyWrongCodesEndTheVerification();
	void testVerifyUser_NewCodeResetsTheAttempts();
	void testRemoveVerificationData_EndsTheVerification();
	void testVerifyUser_CodeThatCannotBeRemovedStaysBlocked();
	void testGenerateVerificationData_FailsWhileTheOldCodeStays();

	// Documents of the personal spaces given under contracts with people
	void testPersonalShare_GivesTheDocumentToTheOrganizationBindingTheUser();
	void testPersonalShare_RefusesAUserTheContractDoesNotBind();
	void testPersonalShare_SuspendedAndResumedWhenThePeopleChange();
	void testPersonalShare_FailedCheckOfThePeopleIsTriedAgain();
	void testPersonalShare_AcceptedAsSuspendedWhileTheUserIsNotBound();
	void testPersonalShare_GivingItAgainEndsTheSuspension();
	void testPersonalShare_FollowsTheDistributionOfTheContract();
	void testPersonalShare_TheOrganizationKnowsTheTitlesOfItsContractsWithPeople();
	void testPersonalShare_TheListOfSharesFollowsThePeopleAtOnce();
	void testGrantCache_KeptByAnswersAndRecordsDroppedByAContract();
	void testGroupMembers_ReadInTheDatabaseWithTheNestedGroups();
	void testMemberAcceptances_OnlyOfTheUsersAskedAbout();
	void testJournal_PagesAndTheReminderLookupInTheDatabase();
	void testReceivedGroups_TellTheContractsGivingPermissions();
	void testUnendedContracts_WithoutTheEndedOnesAndTheDraftsOfOthers();
};


