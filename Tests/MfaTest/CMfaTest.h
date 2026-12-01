// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Test of the second factor: TOTP (RFC 6238 test vectors), Base32, authenticated encryption, the key file,
	recovery codes and the manager (enrollment, one-time use, recovery codes, requirement, fail closed).
*/
class CMfaTest: public QObject
{
	Q_OBJECT

private slots:
	void testTotp_Rfc6238Vectors();
	void testTotp_VerifyWindowAndReplay();
	void testBase32_RoundTrip();
	void testEncryption_RoundTripAndTampering();
	void testKeyFile_CreatedOnceOwnerOnly();
	void testRecoveryCodes_HashAndVerify();
	void testManager_EnrollmentAndSignIn();
	void testManager_RecoveryCodeIsUsedOnce();
	void testManager_RequiredForAdministrators();
	void testManager_WithoutKeyFailsClosed();
	void testManager_EnrollmentExpiresAndNeedsRemovalForSecondApp();
	void testManager_StaleEnrollmentKeepsFactor();
	void testManager_ConcurrentUseIsRejected();
	void testManager_FailedReadIsNotNotEnrolled();
	void testCredential_Serialization();
};


