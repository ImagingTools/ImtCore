// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	The account requests of CUserControllerComp: a user changes the own password with the old one,
	the recovery proves the account only by the e-mailed code, the code works once,
	the anonymous recovery requests do not tell which accounts exist,
	and the id of an account is told to its user and to whoever may view users.
*/
class CUserControllerTest: public QObject
{
	Q_OBJECT

private slots:
	// Salted password hashes
	void testCredential_LegacyHashIsRenewedAtSignIn();
	void testCredential_LegacyHashIsKeptWithoutStore();
	void testCredential_UnknownOrEmptyIsRefused();
	void testChangePassword_StoresSaltedHash();

	// Change with the old password
	void testChangeWithOldPassword_Succeeds();
	void testChangeWithWrongOldPassword_IsRefused();
	void testWrongOldPasswords_LockTheAccount();
	void testWrongOldPasswords_LockAnUnknownAccountAlike();
	void testWrongOldPassword_OfAnotherSignedInUserDoesNotCount();
	void testLockedAccount_IsRecoveredAndResetAnyway();
	void testAdminReset_IsTemporaryForAnotherUserOnly();
	void testExpiredTemporaryPassword_IsRefusedButRecovered();
	void testSecondFactor_IsNeededWithTheOldPassword();
	void testSecondFactor_WrongCodesLockTheAccount();
	void testSecondFactor_NotNeededForAdminAndRecovery();
	void testSecondFactor_UnreadableIsRefused();
	void testChangeToEmptyPassword_IsRefused();
	void testChangeWithoutOldPasswordAndCode_IsRefused();
	void testSignedInUserWithoutOldPassword_CannotChangeAnotherPassword();
	void testAdmin_ChangesAnotherPasswordWithoutOldPassword();
	void testForwardedResetRequiresDelegation();
	void testSignedInUserChangesOnlyOwnPassword();

	// Recovery by the e-mailed code
	void testRecoveryWithoutSentCode_IsRefused();
	void testRecoveryWithWrongCode_IsRefused();
	void testRecoveryWithRightCode_SucceedsOnce();
	void testRecoveryByEmail_HashesWithTheLogin();
	void testRecoveryAfterTooManyWrongCodes_IsRefused();
	void testRecoveryCodeOfAnotherUser_IsRefused();
	void testCheckEmailCode_DoesNotUseTheCode();
	void testRecoveryCode_GeneratedDuringAConsumptionStays();

	// Answers to anonymous requests
	void testUnknownAccount_AnswersLikeAWrongPassword();
	void testUnknownAccount_CostsAVerificationLikeAWrongPassword();
	void testEmailOfAnAccount_AnswersLikeAnUnknownEmail();
	void testExternalAccount_AnswersLikeAWrongPasswordUntilProven();
	void testSendEmailCode_UnknownAccountAnswersLikeAKnownOne();
	void testSendEmailCode_FailedSendingAnswersLikeAnUnknownAccount();
	void testCheckEmail_NamesNoAccount();

	// Account ids
	void testGetUserObjectId_OwnAccount();
	void testGetUserObjectId_UserViewerGetsAnotherAccount();
	void testGetUserObjectId_OtherUserGetsNothing();
	void testGetUserObjectId_AnonymousGetsNothing();

	// Limits of the codes of an account
	void testVerification_CodesPerWindowAreLimited();
	void testVerification_ForwardingControllersShareTheLimits();
	void testVerification_ForwardingControllersShareTheWrongCodes();
	void testRecovery_WrongCodesAreNotResetByANewCode();

	// Sessions after a password change
	void testPasswordReset_RemovesTheSessionsOfTheUser();
	void testRecovery_RemovesTheSessionsOfTheUser();
	void testFailedPasswordChange_KeepsTheSessions();

	// Self-registration with a confirmed e-mail
	void testRegistration_CreatesTheUserOnlyWithTheCode();
	void testRegistration_EmailInUseAnswersLikeAFreeOne();
	void testRegistration_AnotherWorkerConfirmsWithASharedStore();
	void testRegistration_WorkersWithoutASharedStoreKeepTheirOwn();
	void testRegistration_UnknownRegistrationIsRefused();

	// Removal of users
	void testRemoveUsers_RemovesTheInvitationsTheySent();
	void testRemoveUsers_ReadsRelatedInvitationsInOneFilteredPass();
	void testRemoveUsers_UsesPointReadsWhenIteratorsAreUnsupported();
	void testRemoveUsers_FailedIteratorDoesNotRemoveInvitations();
	void testRemoveUsers_FailedReadRemovesNoInvitation();
	void testRemoveUsers_FailedInvitationRemovalIsRefused();
	void testRemoveUsers_RefusedWhenTheirOrganizationsCannotBeRead();

	// Setup of the first superuser
	void testSetup_MissingSuperuserIsReportedOnce();
	void testSetup_RefusedSuperuserCreationIsReported();
	void testSetup_SetupTokenIsRequired();
	void testSetup_WithoutSetupTokenStaysOpen();
	void testSetup_CancelStatusDuringCreation();
	void testSetup_ReconnectDuringCreation();
	void testSetup_IssueFailureAndRetry();
	void testSetup_TransportFailureAndRetry();
	void testSetup_RemoteClientAsksForSetupToken();
	void testSetup_RemoteClientOnServerMachineReadsSetupToken();
	void testSetup_RemoteClientWithoutSetupToken();
};


