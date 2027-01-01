// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Tests of the OAuth authorization server: registration, sign-in, codes with PKCE, tokens, rotation, revocation.
*/
class COAuthAuthorizationServerTest: public QObject
{
	Q_OBJECT

private Q_SLOTS:
	void testMetadata();
	void testRegister_ClaudeAndLoopbackAccepted();
	void testRegister_ForeignRedirectRefused();
	void testRegister_DisabledOrLimited();
	void testRegister_ManualWithAdministratorToken();
	void testAuthorize_ShowsEscapedPage();
	void testAuthorize_UnknownClientOrRedirectShowsError();
	void testAuthorize_PkceRequired();
	void testAuthorize_UnknownResourceRefused();
	void testAuthorize_CallbackOriginAllowedByCsp();
	void testFlow_IssuesPersonalAccessTokenOfProduct();
	void testFlow_ConfiguredResourceGivesItsProduct();
	void testSignIn_WrongPasswordAndAttemptLimit();
	void testSignIn_SecondFactorStepIsNoFailedAttempt();
	void testSignIn_SystemUseNotification();
	void testSignIn_DenyAndNoPermissions();
	void testSignIn_ForeignOriginRefused();
	void testSignIn_CanonicalOrigins();
	void testSignIn_ExpiredRequest();
	void testCode_VerifierRedirectClientAndExpiry();
	void testCode_UsedTwiceEndsGrant();
	void testCode_UsedConcurrentlyEndsGrant();
	void testCode_FailedEndingRepeatedOnNextUse();
	void testCode_DefaultResourceNamed();
	void testRefresh_RotatesAndDeletesOldAccessToken();
	void testRefresh_ReusedTokenEndsGrant();
	void testRefresh_TokenOfEarlierRotationEndsGrant();
	void testRefresh_RevokedDuringRotationEndsGrant();
	void testRefresh_FailedDeletionIssuesNothing();
	void testRefresh_RevokedAccessTokenEndsGrant();
	void testRefresh_RemovedAccessTokenRefusedWithoutEnding();
	void testRefresh_IdleAndMaximumLifetime();
	void testRefresh_RotationLimitEndsGrant();
	void testRefresh_OtherClientRefused();
	void testMalformedRecordIdsAreNotLookedUp();
	void testClientAuthentication();
	void testRevoke();
	void testFailedWrite_DeletesIssuedToken();
	void testParseForm();
	void testResource_QueriesBindProduct();
	void testOrganization_UserChoosesWhereTokensWork();
	void testOrganization_OutsideOfAnyAndSingleChoice();
	void testOrganization_RefreshRefusesTokenOfAnotherOrganization();
	void testOpenIdConnect_IdTokenAndUserInfo();
	void testOpenIdConnect_ScopesAndRequestChecks();
	void testOpenIdConnect_OffWithoutSigningKey();
	void testExternalSignIn_ProviderButtonsAndFlow();
	void testExternalSignIn_PendingSecondFactorAndRefusal();
	void testExternalSignIn_BrowserCookieIsPassed();
	void testSignIn_NeedsItsOwnAction();
	void testPages_EnterConfirms();
	void testOpenIdConnect_ShortRsaKeyIsRefused();
};

