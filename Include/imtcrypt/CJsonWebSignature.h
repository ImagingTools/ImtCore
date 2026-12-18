// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtCore/QString>


namespace imtcrypt
{


/**
	JSON Web Signatures in compact serialization (RFC 7515) with asymmetric keys given as JSON Web Keys
	(RFC 7517, RFC 7518) or as PEM: ID tokens and logout tokens of identity providers, the client secret
	of Sign in with Apple and the ID tokens of the own authorization server.

	Algorithms: RS256, RS384, RS512, PS256, PS384, PS512 (RSA keys of at least 2048 bits), ES256, ES384,
	ES512 (P-256, P-384, P-521) and EdDSA (Ed25519). \c none and the HMAC algorithms are refused: a token
	signed with a shared secret cannot be told apart from one the verifier made itself.

	\ingroup Cryptography
*/
class CJsonWebSignature
{
public:
	struct Token
	{
		QJsonObject header;
		QJsonObject payload;

		/**
			The two first parts as received, the input of the signature.
		*/
		QByteArray signingInput;
		QByteArray signature;
	};

	/**
		Split a compact token into its parts. The header and the payload must be JSON objects.
		Nothing is verified.
	*/
	static bool Parse(const QByteArray& compactToken, Token& token, QString* errorPtr = nullptr);

	/**
		Verify the signature with a key of a JSON Web Key Set (the \c keys array of a \c jwks_uri document).
		A key is a candidate if its type fits the algorithm of the header, its \c use is empty or \c sig, its
		\c alg is empty or equal to the algorithm and, when the header names a \c kid, its \c kid is that one.
		\param isKeyFoundPtr	[out] false if no key of the set is a candidate (the provider may have rotated its keys).
	*/
	static bool Verify(const Token& token, const QJsonArray& keys, QString* errorPtr = nullptr, bool* isKeyFoundPtr = nullptr);

	/**
		Verify the signature with one JSON Web Key and the algorithm of the header.
	*/
	static bool VerifyWithKey(const Token& token, const QJsonObject& key, QString* errorPtr = nullptr);

	/**
		Create a compact token. The algorithm is taken from \c alg of the header (RS256, ES256, ... as above).
		\param privateKeyPem	Private key in PEM, PKCS#8 (\c BEGIN PRIVATE KEY, e.g. the .p8 file of Apple) or
								traditional (\c BEGIN RSA PRIVATE KEY, \c BEGIN EC PRIVATE KEY).
		\return the token, empty on failure.
	*/
	static QByteArray Sign(const QJsonObject& header, const QJsonObject& payload, const QByteArray& privateKeyPem, QString* errorPtr = nullptr);

	/**
		Public JSON Web Key of a private key in PEM, for a JWKS document. Empty if the key cannot be read.
		\param keyId	Value of \c kid, left out if empty.
		\param algorithm	Value of \c alg, left out if empty.
	*/
	static QJsonObject GetPublicKey(const QByteArray& privateKeyPem, const QByteArray& keyId = QByteArray(), const QByteArray& algorithm = QByteArray());

	/**
		A new RSA private key (PKCS#8 PEM) of \c bits bits, empty on failure.
	*/
	static QByteArray GenerateRsaPrivateKey(int bits = 2048);

	/**
		Key ID derived from the public key: the JWK thumbprint (RFC 7638), Base64url. Empty if the key cannot be read.
	*/
	static QByteArray GetKeyThumbprint(const QJsonObject& publicKey);

	static QByteArray EncodeBase64Url(const QByteArray& data);
	static bool DecodeBase64Url(const QByteArray& text, QByteArray& data);
};


} // namespace imtcrypt


