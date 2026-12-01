// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CPasswordHasherTest.h"


// STL includes
#include <atomic>
#include <thread>
#include <vector>

// Qt includes
#include <QtCore/QThread>


// ACF includes
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtcrypt/CMD5HashCalculator.h>
#include <imtcrypt/CPasswordHasher.h>


namespace
{


typedef imtcrypt::IPasswordHasher Hasher;


// The lowest allowed count keeps the test fast; the format and the checks do not depend on it
void MakeFastHasher(imtcrypt::CPasswordHasher& hasher)
{
	hasher.SetIterations(imtcrypt::CPasswordHasher::MIN_ITERATIONS);
}


QByteArray Encode(const QByteArray& data)
{
	return data.toBase64(QByteArray::Base64Encoding | QByteArray::OmitTrailingEquals);
}


} // anonymous namespace


void CPasswordHasherTest::testHash_Format()
{
	imtcrypt::CPasswordHasher hasher;
	MakeFastHasher(hasher);

	const QByteArray hash = hasher.HashPassword("Secret_1");
	const QByteArrayList parts = hash.split('$');

	// "", "pbkdf2-sha256", "i=100000", salt, hash
	QCOMPARE(parts.size(), 5);
	QVERIFY(parts[0].isEmpty());
	QCOMPARE(parts[1], QByteArray("pbkdf2-sha256"));
	QCOMPARE(parts[2], QByteArray("i=100000"));
	QCOMPARE(QByteArray::fromBase64(parts[3]).size(), int(imtcrypt::CPasswordHasher::SALT_SIZE));
	QCOMPARE(QByteArray::fromBase64(parts[4]).size(), int(imtcrypt::CPasswordHasher::HASH_SIZE));
	QVERIFY(!hash.contains("Secret_1"));
	QVERIFY(imtcrypt::CPasswordHasher::IsHashOfThisFormat(hash));

	// The default follows the current recommendation for PBKDF2-HMAC-SHA256
	QCOMPARE(imtcrypt::CPasswordHasher().GetIterations(), 600000);
}


void CPasswordHasherTest::testHash_SaltDiffersForTheSamePassword()
{
	imtcrypt::CPasswordHasher hasher;
	MakeFastHasher(hasher);

	const QByteArray first = hasher.HashPassword("Secret_1");
	const QByteArray second = hasher.HashPassword("Secret_1");

	QVERIFY(first != second);
	QVERIFY(first.split('$')[3] != second.split('$')[3]);
	QCOMPARE(hasher.VerifyPassword("alice", "Secret_1", first), Hasher::VR_MATCH);
	QCOMPARE(hasher.VerifyPassword("alice", "Secret_1", second), Hasher::VR_MATCH);
}


void CPasswordHasherTest::testHash_KnownVector()
{
	// RFC 7914, section 11: PBKDF2-HMAC-SHA256 of "passwd" with salt "salt" and 1 iteration
	const QByteArray key = imtcrypt::CPasswordHasher::DeriveKey("passwd", "salt", 1);
	QCOMPARE(key.toHex(), QByteArray("55ac046e56e3089fec1691c22544b605f94185216dde0465e68b9d57c20dacbc"));

	// A stored value made elsewhere with the same parameters is verified
	imtcrypt::CPasswordHasher hasher;
	MakeFastHasher(hasher);
	const QByteArray salt("0123456789abcdef");
	const QByteArray stored = "$pbkdf2-sha256$i=100000$" + Encode(salt) + '$' + Encode(imtcrypt::CPasswordHasher::DeriveKey("Secret_1", salt, 100000));
	QCOMPARE(hasher.VerifyPassword("alice", "Secret_1", stored), Hasher::VR_MATCH);
}


void CPasswordHasherTest::testVerify_MatchAndMismatch()
{
	imtcrypt::CPasswordHasher hasher;
	MakeFastHasher(hasher);

	const QByteArray hash = hasher.HashPassword("Secret_1");

	QCOMPARE(hasher.VerifyPassword("alice", "Secret_1", hash), Hasher::VR_MATCH);
	QCOMPARE(hasher.VerifyPassword("alice", "Secret_2", hash), Hasher::VR_MISMATCH);
	QCOMPARE(hasher.VerifyPassword("alice", "secret_1", hash), Hasher::VR_MISMATCH);
	QCOMPARE(hasher.VerifyPassword("alice", QByteArray(), hash), Hasher::VR_MISMATCH);

	// The login is not part of a salted hash: a renamed user keeps his password
	QCOMPARE(hasher.VerifyPassword("bob", "Secret_1", hash), Hasher::VR_MATCH);
}


void CPasswordHasherTest::testVerify_DamagedValuesDoNotMatch()
{
	imtcrypt::CPasswordHasher hasher;
	MakeFastHasher(hasher);

	const QByteArray hash = hasher.HashPassword("Secret_1");
	const QByteArrayList parts = hash.split('$');

	QByteArray changedKey = QByteArray::fromBase64(parts[4]);
	changedKey[0] = char(changedKey[0] ^ 1);
	QByteArray changedSalt = QByteArray::fromBase64(parts[3]);
	changedSalt[0] = char(changedSalt[0] ^ 1);

	const QByteArrayList damagedValues = {
		QByteArray(),
		"$pbkdf2-sha256$",
		"$pbkdf2-sha256$i=100000$" + parts[3],
		"$pbkdf2-sha256$i=100000$" + parts[3] + '$' + Encode(changedKey),
		"$pbkdf2-sha256$i=100000$" + Encode(changedSalt) + '$' + parts[4],
		"$pbkdf2-sha256$i=100001$" + parts[3] + '$' + parts[4],
		"$pbkdf2-sha256$x=100000$" + parts[3] + '$' + parts[4],
		"$pbkdf2-sha256$i=abc$" + parts[3] + '$' + parts[4],
		"$pbkdf2-sha256$i=999$" + parts[3] + '$' + parts[4],
		"$pbkdf2-sha256$i=2000000000$" + parts[3] + '$' + parts[4],
		"$pbkdf2-sha256$i=100000$" + parts[3] + '$' + parts[4] + "$extra",
		"$pbkdf2-sha256$i=100000$!!!$" + parts[4],
		"$pbkdf2-sha256$i=100000$" + parts[3] + '$' + parts[4].left(10),
		hash.left(hash.size() - 1),
	};

	for (const QByteArray& value : damagedValues){
		QVERIFY2(hasher.VerifyPassword("alice", "Secret_1", value) == Hasher::VR_MISMATCH, value.constData());
	}

	// Another algorithm is not supported: the value cannot be checked
	QCOMPARE(hasher.VerifyPassword("alice", "Secret_1", "$pbkdf2-sha512$i=100000$" + parts[3] + '$' + parts[4]), Hasher::VR_UNVERIFIABLE);

	// A correct value with a trivial iteration count is not trusted
	const QByteArray salt = QByteArray::fromBase64(parts[3]);
	const QByteArray weakValue = "$pbkdf2-sha256$i=999$" + parts[3] + '$' + Encode(imtcrypt::CPasswordHasher::DeriveKey("Secret_1", salt, 999));
	QCOMPARE(hasher.VerifyPassword("alice", "Secret_1", weakValue), Hasher::VR_MISMATCH);
	const QByteArray lowValue = "$pbkdf2-sha256$i=1000$" + parts[3] + '$' + Encode(imtcrypt::CPasswordHasher::DeriveKey("Secret_1", salt, 1000));
	QCOMPARE(hasher.VerifyPassword("alice", "Secret_1", lowValue), Hasher::VR_MATCH_NEEDS_REHASH);
}


void CPasswordHasherTest::testVerify_FewerIterationsNeedRehash()
{
	imtcrypt::CPasswordHasher oldHasher;
	MakeFastHasher(oldHasher);
	const QByteArray oldHash = oldHasher.HashPassword("Secret_1");

	imtcrypt::CPasswordHasher hasher;
	hasher.SetIterations(imtcrypt::CPasswordHasher::MIN_ITERATIONS + 1);

	QCOMPARE(hasher.VerifyPassword("alice", "Secret_1", oldHash), Hasher::VR_MATCH_NEEDS_REHASH);
	QCOMPARE(hasher.VerifyPassword("alice", "Secret_2", oldHash), Hasher::VR_MISMATCH);

	// More iterations than configured are kept: lowering the setting does not weaken stored hashes
	QCOMPARE(oldHasher.VerifyPassword("alice", "Secret_1", hasher.HashPassword("Secret_1")), Hasher::VR_MATCH);
}


void CPasswordHasherTest::testVerify_LegacyHash()
{
	imtcrypt::CMD5HashCalculator legacyGenerator;
	imtcrypt::CPasswordHasher hasher;
	MakeFastHasher(hasher);
	hasher.SetLegacyHashGenerator(&legacyGenerator);

	const QByteArray legacyHash = legacyGenerator.GenerateHash(QByteArray("alice") + "Secret_1");
	QCOMPARE(legacyHash, QCryptographicHash::hash("aliceSecret_1", QCryptographicHash::Md5).toHex());

	QCOMPARE(hasher.VerifyPassword("alice", "Secret_1", legacyHash), Hasher::VR_MATCH_NEEDS_REHASH);
	QCOMPARE(hasher.VerifyPassword("alice", "Secret_2", legacyHash), Hasher::VR_MISMATCH);

	// The older format includes the login
	QCOMPARE(hasher.VerifyPassword("bob", "Secret_1", legacyHash), Hasher::VR_MISMATCH);

	// Upper case hex was never stored: a value that differs only in the case does not match
	QCOMPARE(hasher.VerifyPassword("alice", "Secret_1", legacyHash.toUpper()), Hasher::VR_MISMATCH);
}


void CPasswordHasherTest::testVerify_LegacyHashWithoutGenerator()
{
	imtcrypt::CPasswordHasher hasher;
	MakeFastHasher(hasher);

	const QByteArray legacyHash = imtcrypt::CMD5HashCalculator().GenerateHash(QByteArray("alice") + "Secret_1");

	QCOMPARE(hasher.VerifyPassword("alice", "Secret_1", legacyHash), Hasher::VR_UNVERIFIABLE);
}


void CPasswordHasherTest::testPassword_TooLongIsRefused()
{
	imtcrypt::CPasswordHasher hasher;
	MakeFastHasher(hasher);

	const QByteArray longest(imtcrypt::CPasswordHasher::MAX_PASSWORD_SIZE, 'a');
	const QByteArray hash = hasher.HashPassword(longest);
	QVERIFY(!hash.isEmpty());
	QCOMPARE(hasher.VerifyPassword("alice", longest, hash), Hasher::VR_MATCH);

	const QByteArray tooLong = longest + 'a';
	QVERIFY(hasher.HashPassword(tooLong).isEmpty());
	QCOMPARE(hasher.VerifyPassword("alice", tooLong, hash), Hasher::VR_MISMATCH);
}


void CPasswordHasherTest::testIterations_AreBounded()
{
	imtcrypt::CPasswordHasher hasher;

	hasher.SetIterations(1000);
	QCOMPARE(hasher.GetIterations(), int(imtcrypt::CPasswordHasher::MIN_ITERATIONS));

	hasher.SetIterations(imtcrypt::CPasswordHasher::MAX_ITERATIONS + 1);
	QCOMPARE(hasher.GetIterations(), int(imtcrypt::CPasswordHasher::MAX_ITERATIONS));
}


void CPasswordHasherTest::testParallelDerivations_AreLimited()
{
	imtcrypt::CPasswordHasher hasher;
	hasher.SetIterations(imtcrypt::CPasswordHasher::MIN_ITERATIONS);

	// Automatic: half of the cores, at least one
	QCOMPARE(hasher.GetMaxParallelDerivations(), qMax(1, QThread::idealThreadCount() / 2));

	hasher.SetMaxParallelDerivations(3);
	QCOMPARE(hasher.GetMaxParallelDerivations(), 3);

	hasher.SetMaxParallelDerivations(1);
	QCOMPARE(hasher.GetMaxParallelDerivations(), 1);

	// With one slot, concurrent callers wait for each other and all finish
	std::atomic<int> matches(0);
	const QByteArray hash = hasher.HashPassword("Secret_1");

	std::vector<std::thread> threads;
	for (int index = 0; index < 4; ++index){
		threads.emplace_back([&hasher, &hash, &matches](){
			if (hasher.VerifyPassword("alice", "Secret_1", hash) == imtcrypt::IPasswordHasher::VR_MATCH){
				++matches;
			}
		});
	}

	for (std::thread& thread : threads){
		thread.join();
	}

	QCOMPARE(matches.load(), 4);
}


I_ADD_TEST(CPasswordHasherTest);


