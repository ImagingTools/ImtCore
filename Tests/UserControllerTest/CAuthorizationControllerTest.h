// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	The system use notification of CAuthorizationControllerComp (IEC 62443-4-2 CR 1.12): what the public query tells,
	and the sign-ins refused without the acceptance before the credentials are checked.
*/
class CAuthorizationControllerTest: public QObject
{
	Q_OBJECT

private slots:
	// GetSystemUseNotification
	void testGetSystemUseNotification_NotConfigured();
	void testGetSystemUseNotification_TextAndAcknowledgment();
	void testGetSystemUseNotification_EmptyTextNeedsNoAcknowledgment();

	// Sign-in
	void testAuthorization_RefusedWithoutAcceptanceBeforeCredentials();
	void testAuthorization_AcceptedGoesOnToCredentials();
	void testAuthorization_NoAcceptanceNeededWithoutAcknowledgment();
	void testUserToken_RefusedWithoutAcceptanceBeforeCredentials();

	// Sign-in with an external account
	void testBeginExternalLogin_RefusedWithoutAcceptance();
	void testBeginExternalLogin_LanguageOfApplication();
	void testBeginExternalLogin_LinkNeedsNoAcceptance();

	// GetSpaceAccess
	void testAuthorization_PasswordRefusedWhereTheProviderIsRequired();
	void testFindExternalLoginProvider_ByDomain();
	void testCompleteExternalLogin_AsksForSecondFactor();
	void testCompleteExternalLogin_SecondFactorTriesAreLimited();
	void testCompleteExternalLogin_TrustsSecondFactorOfProvider();
	void testCompleteExternalLogin_SecondFactorOfOwnPageIsNotAskedAgain();
	void testCompleteExternalLogin_RequiredSecondFactorWithoutPassword();
	void testCompleteExternalLogin_BrowserKeyIsChecked();
	void testGetSpaceAccess_OwnerCreatorAndMember();
	void testGetSpaceAccess_NonmemberWithDelegatedAccess();
	void testGetSpaceAccess_PersonalSpaceOwnership();
	void testGetSpaceAccess_PersonalAccessToken();
	void testGetSpaceAccess_FailedBindingRead();
	void testGetSpaceAccess_FailedMembershipRead();

	// GetPermissions and Authorization in the personal space
	void testGlobalPermissions_MemberOfAnOrganizationWithTheWholeScope();
	void testGlobalPermissions_UserWithoutOrganizations();
};


