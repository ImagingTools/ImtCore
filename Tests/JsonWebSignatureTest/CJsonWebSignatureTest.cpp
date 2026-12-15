// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CJsonWebSignatureTest.h"


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QJsonDocument>

// OpenSSL includes
#include <openssl/evp.h>
#include <openssl/pem.h>

// ACF includes
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtcrypt/CJsonWebSignature.h>


using imtcrypt::CJsonWebSignature;


namespace
{


QByteArray WritePrivateKey(EVP_PKEY* keyPtr)
{
	std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> key(keyPtr, &EVP_PKEY_free);
	std::unique_ptr<BIO, decltype(&BIO_free)> bio(BIO_new(BIO_s_mem()), &BIO_free);
	if (!key || !bio || PEM_write_bio_PrivateKey(bio.get(), key.get(), nullptr, nullptr, 0, nullptr, nullptr) <= 0){
		return QByteArray();
	}

	char* dataPtr = nullptr;
	const long length = BIO_get_mem_data(bio.get(), &dataPtr);

	return QByteArray(dataPtr, int(length));
}


QJsonObject CreateHeader(const QString& algorithm, const QString& keyId = QString())
{
	QJsonObject header;
	header.insert(QStringLiteral("alg"), algorithm);
	header.insert(QStringLiteral("typ"), QStringLiteral("JWT"));
	if (!keyId.isEmpty()){
		header.insert(QStringLiteral("kid"), keyId);
	}

	return header;
}


QJsonObject CreatePayload()
{
	QJsonObject payload;
	payload.insert(QStringLiteral("iss"), QStringLiteral("https://idp.example.org"));
	payload.insert(QStringLiteral("sub"), QStringLiteral("user-1"));
	payload.insert(QStringLiteral("aud"), QStringLiteral("client"));

	return payload;
}


CJsonWebSignature::Token ParseToken(const QByteArray& compactToken)
{
	CJsonWebSignature::Token token;
	CJsonWebSignature::Parse(compactToken, token);

	return token;
}


// A token whose header was replaced, signed by nobody
QByteArray ReplaceHeader(const QByteArray& compactToken, const QJsonObject& header)
{
	const QList<QByteArray> parts = compactToken.split('.');

	return CJsonWebSignature::EncodeBase64Url(QJsonDocument(header).toJson(QJsonDocument::Compact)) + '.' + parts.value(1) + '.' + parts.value(2);
}


} // namespace


void CJsonWebSignatureTest::initTestCase()
{
	m_rsaKey = CJsonWebSignature::GenerateRsaPrivateKey(2048);
	m_secondRsaKey = CJsonWebSignature::GenerateRsaPrivateKey(2048);
	m_ecP256Key = WritePrivateKey(EVP_EC_gen("P-256"));
	m_ecP384Key = WritePrivateKey(EVP_EC_gen("P-384"));
	m_ecP521Key = WritePrivateKey(EVP_EC_gen("P-521"));
	m_ed25519Key = WritePrivateKey(EVP_PKEY_Q_keygen(nullptr, nullptr, "ED25519"));

	QVERIFY(m_rsaKey.startsWith("-----BEGIN PRIVATE KEY-----"));
	QVERIFY(!m_secondRsaKey.isEmpty());
	QVERIFY(!m_ecP256Key.isEmpty());
	QVERIFY(!m_ecP384Key.isEmpty());
	QVERIFY(!m_ecP521Key.isEmpty());
	QVERIFY(!m_ed25519Key.isEmpty());

	// Keys shorter than 2048 bits are not generated
	QVERIFY(CJsonWebSignature::GenerateRsaPrivateKey(1024).isEmpty());
}


void CJsonWebSignatureTest::testRoundTrip_data()
{
	QTest::addColumn<QString>("algorithm");
	QTest::addColumn<QByteArray>("privateKey");

	QTest::newRow("RS256") << QStringLiteral("RS256") << m_rsaKey;
	QTest::newRow("RS384") << QStringLiteral("RS384") << m_rsaKey;
	QTest::newRow("RS512") << QStringLiteral("RS512") << m_rsaKey;
	QTest::newRow("PS256") << QStringLiteral("PS256") << m_rsaKey;
	QTest::newRow("PS384") << QStringLiteral("PS384") << m_rsaKey;
	QTest::newRow("PS512") << QStringLiteral("PS512") << m_rsaKey;
	QTest::newRow("ES256") << QStringLiteral("ES256") << m_ecP256Key;
	QTest::newRow("ES384") << QStringLiteral("ES384") << m_ecP384Key;
	QTest::newRow("ES512") << QStringLiteral("ES512") << m_ecP521Key;
	QTest::newRow("EdDSA") << QStringLiteral("EdDSA") << m_ed25519Key;
}


void CJsonWebSignatureTest::testRoundTrip()
{
	QFETCH(QString, algorithm);
	QFETCH(QByteArray, privateKey);

	QString error;
	const QByteArray compactToken = CJsonWebSignature::Sign(CreateHeader(algorithm), CreatePayload(), privateKey, &error);
	QVERIFY2(!compactToken.isEmpty(), qPrintable(error));

	CJsonWebSignature::Token token;
	QVERIFY2(CJsonWebSignature::Parse(compactToken, token, &error), qPrintable(error));
	QCOMPARE(token.payload, CreatePayload());
	QCOMPARE(token.header.value(QStringLiteral("alg")).toString(), algorithm);

	const QJsonObject publicKey = CJsonWebSignature::GetPublicKey(privateKey, "key-1", algorithm.toLatin1());
	QVERIFY(!publicKey.isEmpty());
	QCOMPARE(publicKey.value(QStringLiteral("kid")).toString(), QStringLiteral("key-1"));
	QCOMPARE(publicKey.value(QStringLiteral("use")).toString(), QStringLiteral("sig"));

	// The public key holds no private member
	QVERIFY(!publicKey.contains(QStringLiteral("d")));
	QVERIFY(!publicKey.contains(QStringLiteral("p")));

	QVERIFY2(CJsonWebSignature::VerifyWithKey(token, publicKey, &error), qPrintable(error));

	bool isKeyFound = false;
	QVERIFY2(CJsonWebSignature::Verify(token, QJsonArray() << publicKey, &error, &isKeyFound), qPrintable(error));
	QVERIFY(isKeyFound);
}


void CJsonWebSignatureTest::testTamperedTokenIsRejected()
{
	const QByteArray compactToken = CJsonWebSignature::Sign(CreateHeader(QStringLiteral("RS256")), CreatePayload(), m_rsaKey);
	const QJsonObject publicKey = CJsonWebSignature::GetPublicKey(m_rsaKey);

	// Another payload under the same signature
	QJsonObject payload = CreatePayload();
	payload.insert(QStringLiteral("sub"), QStringLiteral("admin"));
	const QList<QByteArray> parts = compactToken.split('.');
	const QByteArray forgedToken = parts[0] + '.' + CJsonWebSignature::EncodeBase64Url(QJsonDocument(payload).toJson(QJsonDocument::Compact)) + '.' + parts[2];

	QString error;
	QVERIFY(!CJsonWebSignature::VerifyWithKey(ParseToken(forgedToken), publicKey, &error));
	QVERIFY(!error.isEmpty());

	// A signature of another key
	QVERIFY(!CJsonWebSignature::VerifyWithKey(ParseToken(compactToken), CJsonWebSignature::GetPublicKey(m_secondRsaKey)));

	// ECDSA: a flipped bit and a signature of the wrong length
	const QByteArray ecToken = CJsonWebSignature::Sign(CreateHeader(QStringLiteral("ES256")), CreatePayload(), m_ecP256Key);
	const QJsonObject ecPublicKey = CJsonWebSignature::GetPublicKey(m_ecP256Key);
	CJsonWebSignature::Token token = ParseToken(ecToken);
	QVERIFY(CJsonWebSignature::VerifyWithKey(token, ecPublicKey));

	token.signature[5] = char(token.signature[5] ^ 0x01);
	QVERIFY(!CJsonWebSignature::VerifyWithKey(token, ecPublicKey));

	token = ParseToken(ecToken);
	token.signature.chop(1);
	QVERIFY(!CJsonWebSignature::VerifyWithKey(token, ecPublicKey));
}


void CJsonWebSignatureTest::testRefusedAlgorithms()
{
	const QByteArray compactToken = CJsonWebSignature::Sign(CreateHeader(QStringLiteral("RS256")), CreatePayload(), m_rsaKey);
	const QJsonObject publicKey = CJsonWebSignature::GetPublicKey(m_rsaKey);

	const QStringList refusedAlgorithms = QStringList() << QStringLiteral("none") << QStringLiteral("HS256") << QStringLiteral("") << QStringLiteral("rs256");
	for (const QString& algorithm : refusedAlgorithms){
		QByteArray forgedToken = ReplaceHeader(compactToken, CreateHeader(algorithm));
		if (algorithm == QStringLiteral("none")){
			forgedToken = forgedToken.left(forgedToken.lastIndexOf('.') + 1);
		}

		QString error;
		QVERIFY2(!CJsonWebSignature::VerifyWithKey(ParseToken(forgedToken), publicKey, &error), qPrintable(algorithm));
		QVERIFY(!CJsonWebSignature::Verify(ParseToken(forgedToken), QJsonArray() << publicKey));

		// Nothing is signed with them either
		QVERIFY(CJsonWebSignature::Sign(CreateHeader(algorithm), CreatePayload(), m_rsaKey).isEmpty());
	}

	// HS256 with the public key as shared secret, the classic confusion attack, needs a symmetric key type
	QJsonObject octetKey;
	octetKey.insert(QStringLiteral("kty"), QStringLiteral("oct"));
	octetKey.insert(QStringLiteral("k"), QStringLiteral("c2VjcmV0"));
	QVERIFY(!CJsonWebSignature::VerifyWithKey(ParseToken(ReplaceHeader(compactToken, CreateHeader(QStringLiteral("HS256")))), octetKey));
}


void CJsonWebSignatureTest::testKeyOfOtherTypeIsRejected()
{
	// An RSA signature presented as ES256 and checked with the RSA key
	const QByteArray rsaToken = CJsonWebSignature::Sign(CreateHeader(QStringLiteral("RS256")), CreatePayload(), m_rsaKey);
	QVERIFY(!CJsonWebSignature::VerifyWithKey(ParseToken(ReplaceHeader(rsaToken, CreateHeader(QStringLiteral("ES256")))), CJsonWebSignature::GetPublicKey(m_rsaKey)));

	// ES384 with a P-256 key
	const QByteArray ecToken = CJsonWebSignature::Sign(CreateHeader(QStringLiteral("ES256")), CreatePayload(), m_ecP256Key);
	QVERIFY(!CJsonWebSignature::VerifyWithKey(ParseToken(ReplaceHeader(ecToken, CreateHeader(QStringLiteral("ES384")))), CJsonWebSignature::GetPublicKey(m_ecP256Key)));

	// Signing refuses a key that does not fit the algorithm
	QString error;
	QVERIFY(CJsonWebSignature::Sign(CreateHeader(QStringLiteral("ES256")), CreatePayload(), m_rsaKey, &error).isEmpty());
	QVERIFY(!error.isEmpty());
	QVERIFY(CJsonWebSignature::Sign(CreateHeader(QStringLiteral("RS256")), CreatePayload(), m_ecP256Key).isEmpty());
	QVERIFY(CJsonWebSignature::Sign(CreateHeader(QStringLiteral("ES256")), CreatePayload(), m_ecP384Key).isEmpty());
	QVERIFY(CJsonWebSignature::Sign(CreateHeader(QStringLiteral("RS256")), CreatePayload(), "not a key").isEmpty());
}


void CJsonWebSignatureTest::testShortRsaKeyIsRejected()
{
	const QByteArray shortKey = WritePrivateKey(EVP_RSA_gen(1024));
	QVERIFY(!shortKey.isEmpty());

	QVERIFY(CJsonWebSignature::Sign(CreateHeader(QStringLiteral("RS256")), CreatePayload(), shortKey).isEmpty());

	// A token of a 1024-bit key is not accepted with it
	std::unique_ptr<BIO, decltype(&BIO_free)> bio(BIO_new_mem_buf(shortKey.constData(), int(shortKey.size())), &BIO_free);
	std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> key(PEM_read_bio_PrivateKey(bio.get(), nullptr, nullptr, nullptr), &EVP_PKEY_free);
	QVERIFY(key);

	const QByteArray signingInput = CJsonWebSignature::EncodeBase64Url(QJsonDocument(CreateHeader(QStringLiteral("RS256"))).toJson(QJsonDocument::Compact)) + '.' +
				CJsonWebSignature::EncodeBase64Url(QJsonDocument(CreatePayload()).toJson(QJsonDocument::Compact));
	std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> context(EVP_MD_CTX_new(), &EVP_MD_CTX_free);
	QVERIFY(EVP_DigestSignInit(context.get(), nullptr, EVP_sha256(), nullptr, key.get()) > 0);
	size_t length = 0;
	QVERIFY(EVP_DigestSign(context.get(), nullptr, &length, reinterpret_cast<const uchar*>(signingInput.constData()), size_t(signingInput.size())) > 0);
	QByteArray signature(int(length), '\0');
	QVERIFY(EVP_DigestSign(context.get(), reinterpret_cast<uchar*>(signature.data()), &length, reinterpret_cast<const uchar*>(signingInput.constData()), size_t(signingInput.size())) > 0);

	const QByteArray compactToken = signingInput + '.' + CJsonWebSignature::EncodeBase64Url(signature);
	QString error;
	QVERIFY(!CJsonWebSignature::VerifyWithKey(ParseToken(compactToken), CJsonWebSignature::GetPublicKey(shortKey), &error));
	QVERIFY(error.contains(QStringLiteral("2048")));
}


void CJsonWebSignatureTest::testKeySelectionByKeyId()
{
	const QByteArray compactToken = CJsonWebSignature::Sign(CreateHeader(QStringLiteral("RS256"), QStringLiteral("second")), CreatePayload(), m_secondRsaKey);

	const QJsonArray keys = QJsonArray()
				<< CJsonWebSignature::GetPublicKey(m_ecP256Key, "ec")
				<< CJsonWebSignature::GetPublicKey(m_rsaKey, "first")
				<< CJsonWebSignature::GetPublicKey(m_secondRsaKey, "second");

	QString error;
	QVERIFY2(CJsonWebSignature::Verify(ParseToken(compactToken), keys, &error), qPrintable(error));

	// The kid names the key: the right key under another kid does not count
	const QJsonArray swappedKeys = QJsonArray()
				<< CJsonWebSignature::GetPublicKey(m_rsaKey, "second")
				<< CJsonWebSignature::GetPublicKey(m_secondRsaKey, "first");
	bool isKeyFound = false;
	QVERIFY(!CJsonWebSignature::Verify(ParseToken(compactToken), swappedKeys, &error, &isKeyFound));
	QVERIFY(isKeyFound);

	// Without kid every key of the type is tried
	const QByteArray tokenWithoutKeyId = CJsonWebSignature::Sign(CreateHeader(QStringLiteral("RS256")), CreatePayload(), m_secondRsaKey);
	QVERIFY(CJsonWebSignature::Verify(ParseToken(tokenWithoutKeyId), keys));
}


void CJsonWebSignatureTest::testUnknownKeyIdReportsNoKey()
{
	const QByteArray compactToken = CJsonWebSignature::Sign(CreateHeader(QStringLiteral("RS256"), QStringLiteral("rotated")), CreatePayload(), m_rsaKey);

	bool isKeyFound = true;
	QString error;
	QVERIFY(!CJsonWebSignature::Verify(ParseToken(compactToken), QJsonArray() << CJsonWebSignature::GetPublicKey(m_rsaKey, "old"), &error, &isKeyFound));
	QVERIFY(!isKeyFound);
	QVERIFY(!error.isEmpty());

	// A key whose alg differs from the token is no candidate either
	isKeyFound = true;
	QVERIFY(!CJsonWebSignature::Verify(ParseToken(compactToken), QJsonArray() << CJsonWebSignature::GetPublicKey(m_rsaKey, "rotated", "PS256"), &error, &isKeyFound));
	QVERIFY(!isKeyFound);
}


void CJsonWebSignatureTest::testKeyForEncryptionIsNotUsed()
{
	const QByteArray compactToken = CJsonWebSignature::Sign(CreateHeader(QStringLiteral("RS256")), CreatePayload(), m_rsaKey);

	QJsonObject encryptionKey = CJsonWebSignature::GetPublicKey(m_rsaKey);
	encryptionKey.insert(QStringLiteral("use"), QStringLiteral("enc"));

	bool isKeyFound = true;
	QVERIFY(!CJsonWebSignature::Verify(ParseToken(compactToken), QJsonArray() << encryptionKey, nullptr, &isKeyFound));
	QVERIFY(!isKeyFound);

	// Without use the key is a candidate
	encryptionKey.remove(QStringLiteral("use"));
	QVERIFY(CJsonWebSignature::Verify(ParseToken(compactToken), QJsonArray() << encryptionKey));
}


void CJsonWebSignatureTest::testCriticalHeaderIsRejected()
{
	QJsonObject header = CreateHeader(QStringLiteral("RS256"));
	header.insert(QStringLiteral("crit"), QJsonArray() << QStringLiteral("exp"));

	const QByteArray compactToken = CJsonWebSignature::Sign(header, CreatePayload(), m_rsaKey);
	QVERIFY(!compactToken.isEmpty());

	QString error;
	QVERIFY(!CJsonWebSignature::Verify(ParseToken(compactToken), QJsonArray() << CJsonWebSignature::GetPublicKey(m_rsaKey), &error));
	QVERIFY(error.contains(QStringLiteral("critical")));
}


void CJsonWebSignatureTest::testParseRejectsMalformedTokens()
{
	CJsonWebSignature::Token token;

	QVERIFY(!CJsonWebSignature::Parse("", token));
	QVERIFY(!CJsonWebSignature::Parse("a.b", token));
	QVERIFY(!CJsonWebSignature::Parse("a.b.c.d", token));
	QVERIFY(!CJsonWebSignature::Parse("!!!.e30.c2ln", token));

	// The header is not a JSON object
	const QByteArray header = CJsonWebSignature::EncodeBase64Url("[1]");
	const QByteArray payload = CJsonWebSignature::EncodeBase64Url("{}");
	QVERIFY(!CJsonWebSignature::Parse(header + '.' + payload + ".c2ln", token));

	const QByteArray validHeader = CJsonWebSignature::EncodeBase64Url(R"({"alg":"RS256"})");
	QVERIFY(CJsonWebSignature::Parse(validHeader + '.' + payload + ".c2ln", token));
	QCOMPARE(token.signature, QByteArrayLiteral("sig"));
	QCOMPARE(token.signingInput, validHeader + '.' + payload);
}


void CJsonWebSignatureTest::testThumbprintRfc7638()
{
	// RFC 7638, 3.1
	QJsonObject key;
	key.insert(QStringLiteral("kty"), QStringLiteral("RSA"));
	key.insert(QStringLiteral("n"), QStringLiteral(
				"0vx7agoebGcQSuuPiLJXZptN9nndrQmbXEps2aiAFbWhM78LhWx4cbbfAAtVT86zwu1RK7aPFFxuhDR1L6tSoc_BJECPebWKRXjBZCiFV4n3oknjhMs"
				"tn64tZ_2W-5JsGY4Hc5n9yBXArwl93lqt7_RN5w6Cf0h4QyQ5v-65YGjQR0_FDW2QvzqY368QQMicAtaSqzs8KJZgnYb9c7d0zgdAZHzu6qMQvRL5h"
				"ajrn1n91CbOpbISD08qNLyrdkt-bFTWhAI4vMQFh6WeZu0fM4lFd2NcRwr3XPksINHaQ-G_xBniIqbw0Ls1jF44-csFCur-kEgU8awapJzKnqDKgw"));
	key.insert(QStringLiteral("e"), QStringLiteral("AQAB"));
	key.insert(QStringLiteral("alg"), QStringLiteral("RS256"));
	key.insert(QStringLiteral("kid"), QStringLiteral("2011-04-29"));

	QCOMPARE(CJsonWebSignature::GetKeyThumbprint(key), QByteArrayLiteral("NzbLsXh8uDCcd-6MNwXF4W_7noWXFZAfHkxZsRGC9Xs"));

	// A key without a required member has no thumbprint
	key.remove(QStringLiteral("e"));
	QVERIFY(CJsonWebSignature::GetKeyThumbprint(key).isEmpty());
}


void CJsonWebSignatureTest::testInvalidEcPointIsRejected()
{
	const QByteArray compactToken = CJsonWebSignature::Sign(CreateHeader(QStringLiteral("ES256")), CreatePayload(), m_ecP256Key);

	QJsonObject publicKey = CJsonWebSignature::GetPublicKey(m_ecP256Key);
	QByteArray y;
	QVERIFY(CJsonWebSignature::DecodeBase64Url(publicKey.value(QStringLiteral("y")).toString().toLatin1(), y));
	y[31] = char(y[31] ^ 0x01);
	publicKey.insert(QStringLiteral("y"), QString::fromLatin1(CJsonWebSignature::EncodeBase64Url(y)));

	QString error;
	QVERIFY(!CJsonWebSignature::VerifyWithKey(ParseToken(compactToken), publicKey, &error));
	QVERIFY(!error.isEmpty());
}


void CJsonWebSignatureTest::testTokensOfOtherImplementation_data()
{
	// Generated with PyJWT 2.15 and pyca/cryptography 50: the signature formats must match other implementations,
	// not only our own signing (ECDSA r||s, PSS salt length, Ed25519).
	QTest::addColumn<QByteArray>("jwk");
	QTest::addColumn<QByteArray>("token");

	QTest::newRow("RS256") << QByteArrayLiteral("{\"kty\":\"RSA\",\"key_ops\":[\"verify\"],\"n\":\"qpNlJGXVejQDqvCC8idbrHZuLZ_wDxplfK4MRp3lZldJgRkw3o2EWjZrXO7D7_Vx3RKD1dCC5XUhMSVC9BsV8ulrmBK_FlXauuNQmJXBRdQc1o2227d7__ze1x2GNQg3onFWsrSa0gnuBnmk85oQRTS_tlc7e32oQpHampTcA7pdrecCJhLOqDRatl-7D_z-qiCGZg2nkZSQL7NJiDf6d3-TPr32X5M4CSPH5NCo9mv9fVH7ofYCtcEreHQuSTryLAfbATmC0ifSZFwekEPLDPBnm4J6BcGcrWP3-AcIj4LecIVT9Uv7R3G8FLsPzbUSY7Q99uT_VqZGAudUWabebQ\",\"e\":\"AQAB\",\"kid\":\"k-RS256\"}") << QByteArrayLiteral("eyJhbGciOiJSUzI1NiIsImtpZCI6ImstUlMyNTYiLCJ0eXAiOiJKV1QifQ.eyJpc3MiOiJodHRwczovL2lkcC5leGFtcGxlIiwic3ViIjoiaW50ZXJvcCIsImF1ZCI6ImNsaWVudCJ9.nXvN7QaajWwKFtpTTHjymI2EI-Xc4s2yaTRnMEepLz1c2jmRAXGaJsALk1txOp56-TzzfXGIhATLTt1JT3ynuVgCTZ24qouuxws2v23_G4UZ8zOiuvEim_iKWJkri197YUylZjPeUCuH1S835mnG8HdB4GK3_xE3nkN_Pj9rXLR-BjgpEbTKALN7UGyYEwykZVIlxW79b6a3uyl3aHwwWSxir8oUnwsGYMvufngecqGL6mwHfmcrgp8wnEryv7LtezuO1hh3pdP6EFO20RBjpOAXTokshNnD46zz_-igrY-mfSxZCzupPfhDGbjDSfjxpJKY-EKsJwRInCjZQ1XH4Q");
	QTest::newRow("PS256") << QByteArrayLiteral("{\"kty\":\"RSA\",\"key_ops\":[\"verify\"],\"n\":\"qpNlJGXVejQDqvCC8idbrHZuLZ_wDxplfK4MRp3lZldJgRkw3o2EWjZrXO7D7_Vx3RKD1dCC5XUhMSVC9BsV8ulrmBK_FlXauuNQmJXBRdQc1o2227d7__ze1x2GNQg3onFWsrSa0gnuBnmk85oQRTS_tlc7e32oQpHampTcA7pdrecCJhLOqDRatl-7D_z-qiCGZg2nkZSQL7NJiDf6d3-TPr32X5M4CSPH5NCo9mv9fVH7ofYCtcEreHQuSTryLAfbATmC0ifSZFwekEPLDPBnm4J6BcGcrWP3-AcIj4LecIVT9Uv7R3G8FLsPzbUSY7Q99uT_VqZGAudUWabebQ\",\"e\":\"AQAB\",\"kid\":\"k-PS256\"}") << QByteArrayLiteral("eyJhbGciOiJQUzI1NiIsImtpZCI6ImstUFMyNTYiLCJ0eXAiOiJKV1QifQ.eyJpc3MiOiJodHRwczovL2lkcC5leGFtcGxlIiwic3ViIjoiaW50ZXJvcCIsImF1ZCI6ImNsaWVudCJ9.VUWgqiWtFgRuCHCrnYPjWHb4fgPHxVcy6_q0xUhSOIbtBzPE5iI13J2auFuUcnRJoW2LfeReSWk_BTBlUC5guXxSLopOSHzWpVn8Er8QKby_skZYJyBtd0otohEcW0PMWv-FklZyIjc5ZQDiefcEb42gnQQDwb-F2nmboeevEeWJS4ofF4edyBx6PwDnuLGHjnwFN8wDxp3jKRO-cVVh9LNu8NURErr0XzwGPx9Ky79I9YKXYLTNyr4XZNDUjN8aGr1s2jWlHdqAv5X6YOtXNqr9-FoWv5sOjlWA7kxTFWkPtOO2pTneidcNpVWjeDgvyOIg9BNsWOTKuhQYzp8oww");
	QTest::newRow("ES256") << QByteArrayLiteral("{\"kty\":\"EC\",\"crv\":\"P-256\",\"x\":\"gZ_OjnLuay-tOQyRqDf9GpaI1Y84lfpe0VoKaxCWAPA\",\"y\":\"hkCNRrWKeMjbCxMdP4hp6AXegrdeFyXYVLwRMIhksXo\",\"kid\":\"k-ES256\"}") << QByteArrayLiteral("eyJhbGciOiJFUzI1NiIsImtpZCI6ImstRVMyNTYiLCJ0eXAiOiJKV1QifQ.eyJpc3MiOiJodHRwczovL2lkcC5leGFtcGxlIiwic3ViIjoiaW50ZXJvcCIsImF1ZCI6ImNsaWVudCJ9.OxGBFTdUuPfyLYa7zHZxm_DkFyOVGLst2znwooAQHDUvZPf_trdrwbsGRUi6Lm3lk0Xm68Mn9zTs7miWKoZ2uw");
	QTest::newRow("ES384") << QByteArrayLiteral("{\"kty\":\"EC\",\"crv\":\"P-384\",\"x\":\"GLKGPbnBbFp9GAWkUGqULRuj6o5WMB_ISfIs-sBKcS9P4vmoLD25ry58oFLvx2mk\",\"y\":\"MX64WQPa6qu4cjLleJA8WLnYPEyLJL9H1n8hgGGX97sncJF5PzZSklOj1j8tjhV-\",\"kid\":\"k-ES384\"}") << QByteArrayLiteral("eyJhbGciOiJFUzM4NCIsImtpZCI6ImstRVMzODQiLCJ0eXAiOiJKV1QifQ.eyJpc3MiOiJodHRwczovL2lkcC5leGFtcGxlIiwic3ViIjoiaW50ZXJvcCIsImF1ZCI6ImNsaWVudCJ9.drCqKtljKZ9fuHvLRDL0GMByIoMVnF0gsBCoLdptsiPzZpSSoLsl_ov8vVjnzQ0WGU-zro7jQW_NL9gwIlML2WcvaE5ExeN0nMwPILF6jYrfiuPH7fh30mQTPv7BJI8c");
	QTest::newRow("EdDSA") << QByteArrayLiteral("{\"x\":\"xXyV57322F9GIZOYVj3-YSjyRHRnv_7KcsDw1mheKVM\",\"kty\":\"OKP\",\"crv\":\"Ed25519\",\"kid\":\"k-EdDSA\"}") << QByteArrayLiteral("eyJhbGciOiJFZERTQSIsImtpZCI6ImstRWREU0EiLCJ0eXAiOiJKV1QifQ.eyJpc3MiOiJodHRwczovL2lkcC5leGFtcGxlIiwic3ViIjoiaW50ZXJvcCIsImF1ZCI6ImNsaWVudCJ9.0vIa4Moi7UNLhCCp5vb2c04txE9tfUmxRklU--kazBRvpHaIv2RUa-eE3UZBJ1Ay6WZdcs2s8OA5gtDeDGeCBA");
}


void CJsonWebSignatureTest::testTokensOfOtherImplementation()
{
	QFETCH(QByteArray, jwk);
	QFETCH(QByteArray, token);

	const QJsonArray keys = QJsonArray() << QJsonDocument::fromJson(jwk).object();

	imtcrypt::CJsonWebSignature::Token parsedToken;
	QVERIFY(imtcrypt::CJsonWebSignature::Parse(token, parsedToken));
	QCOMPARE(parsedToken.payload.value(QStringLiteral("sub")).toString(), QStringLiteral("interop"));

	QString errorMessage;
	QVERIFY2(imtcrypt::CJsonWebSignature::Verify(parsedToken, keys, &errorMessage), qPrintable(errorMessage));

	// One changed character of the payload breaks the signature
	QByteArray tamperedToken = token;
	const int payloadPos = tamperedToken.indexOf('.') + 5;
	tamperedToken[payloadPos] = tamperedToken[payloadPos] == 'A' ? 'B' : 'A';
	QVERIFY(!imtcrypt::CJsonWebSignature::Parse(tamperedToken, parsedToken) || !imtcrypt::CJsonWebSignature::Verify(parsedToken, keys));
}


I_ADD_TEST(CJsonWebSignatureTest);


