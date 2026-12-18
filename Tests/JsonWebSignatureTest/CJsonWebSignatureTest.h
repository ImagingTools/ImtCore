// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Test of the JSON Web Signatures: signing and verification for every accepted algorithm, refused algorithms,
	tampered tokens, key selection from a key set, wrong key types and the JWK thumbprint (RFC 7638).
*/
class CJsonWebSignatureTest: public QObject
{
	Q_OBJECT

private slots:
	void initTestCase();

	void testRoundTrip_data();
	void testRoundTrip();
	void testTamperedTokenIsRejected();
	void testRefusedAlgorithms();
	void testKeyOfOtherTypeIsRejected();
	void testShortRsaKeyIsRejected();
	void testKeySelectionByKeyId();
	void testUnknownKeyIdReportsNoKey();
	void testKeyForEncryptionIsNotUsed();
	void testCriticalHeaderIsRejected();
	void testParseRejectsMalformedTokens();
	void testThumbprintRfc7638();
	void testInvalidEcPointIsRejected();
	void testTokensOfOtherImplementation_data();
	void testTokensOfOtherImplementation();

private:
	QByteArray m_rsaKey;
	QByteArray m_secondRsaKey;
	QByteArray m_ecP256Key;
	QByteArray m_ecP384Key;
	QByteArray m_ecP521Key;
	QByteArray m_ed25519Key;
};


