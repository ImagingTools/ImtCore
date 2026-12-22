// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Test of the password hashing for storage (PBKDF2-HMAC-SHA256, PHC string format) and of the verification and
	renewal of the hashes of the older format (MD5 of login and password).
*/
class CPasswordHasherTest: public QObject
{
	Q_OBJECT

private slots:
	void testHash_Format();
	void testHash_SaltDiffersForTheSamePassword();
	void testHash_KnownVector();
	void testVerify_MatchAndMismatch();
	void testVerify_DamagedValuesDoNotMatch();
	void testVerify_FewerIterationsNeedRehash();
	void testVerify_LegacyHash();
	void testVerify_LegacyHashWithoutGenerator();
	void testPassword_TooLongIsRefused();
	void testIterations_AreBounded();
	void testParallelDerivations_AreLimited();
};


