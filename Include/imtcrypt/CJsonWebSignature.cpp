// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtcrypt/CJsonWebSignature.h>


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QCryptographicHash>
#include <QtCore/QJsonDocument>

// OpenSSL includes
#include <openssl/bio.h>
#include <openssl/bn.h>
#include <openssl/core_names.h>
#include <openssl/ec.h>
#include <openssl/evp.h>
#include <openssl/param_build.h>
#include <openssl/pem.h>
#include <openssl/rsa.h>

// ImtCore includes
#include <imtbase/imtbase.h>


namespace imtcrypt
{


namespace
{


constexpr int s_minRsaBits = 2048;


using KeyPtr = std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)>;
using KeyContextPtr = std::unique_ptr<EVP_PKEY_CTX, decltype(&EVP_PKEY_CTX_free)>;
using DigestContextPtr = std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)>;
using BigNumberPtr = std::unique_ptr<BIGNUM, decltype(&BN_free)>;
using ParamBuilderPtr = std::unique_ptr<OSSL_PARAM_BLD, decltype(&OSSL_PARAM_BLD_free)>;
using ParamsPtr = std::unique_ptr<OSSL_PARAM, decltype(&OSSL_PARAM_free)>;
using BioPtr = std::unique_ptr<BIO, decltype(&BIO_free)>;
using EcSignaturePtr = std::unique_ptr<ECDSA_SIG, decltype(&ECDSA_SIG_free)>;


enum KeyFamily
{
	KF_NONE,
	KF_RSA,
	KF_RSA_PSS,
	KF_EC,
	KF_EDDSA
};


struct Algorithm
{
	KeyFamily family = KF_NONE;
	const EVP_MD* digest = nullptr;

	/**
		Curve of an EC algorithm, as named in a JWK.
	*/
	QString curve;

	/**
		Size of r and of s in an ECDSA signature.
	*/
	int coordinateSize = 0;
};


Algorithm GetAlgorithm(const QString& name)
{
	Algorithm retVal;

	if (name == QStringLiteral("RS256")){
		retVal.family = KF_RSA;
		retVal.digest = EVP_sha256();
	}
	else if (name == QStringLiteral("RS384")){
		retVal.family = KF_RSA;
		retVal.digest = EVP_sha384();
	}
	else if (name == QStringLiteral("RS512")){
		retVal.family = KF_RSA;
		retVal.digest = EVP_sha512();
	}
	else if (name == QStringLiteral("PS256")){
		retVal.family = KF_RSA_PSS;
		retVal.digest = EVP_sha256();
	}
	else if (name == QStringLiteral("PS384")){
		retVal.family = KF_RSA_PSS;
		retVal.digest = EVP_sha384();
	}
	else if (name == QStringLiteral("PS512")){
		retVal.family = KF_RSA_PSS;
		retVal.digest = EVP_sha512();
	}
	else if (name == QStringLiteral("ES256")){
		retVal.family = KF_EC;
		retVal.digest = EVP_sha256();
		retVal.curve = QStringLiteral("P-256");
		retVal.coordinateSize = 32;
	}
	else if (name == QStringLiteral("ES384")){
		retVal.family = KF_EC;
		retVal.digest = EVP_sha384();
		retVal.curve = QStringLiteral("P-384");
		retVal.coordinateSize = 48;
	}
	else if (name == QStringLiteral("ES512")){
		retVal.family = KF_EC;
		retVal.digest = EVP_sha512();
		retVal.curve = QStringLiteral("P-521");
		retVal.coordinateSize = 66;
	}
	else if (name == QStringLiteral("EdDSA")){
		retVal.family = KF_EDDSA;
	}

	return retVal;
}


QByteArray GetKeyType(KeyFamily family)
{
	switch (family){
	case KF_RSA:
	case KF_RSA_PSS:
		return QByteArrayLiteral("RSA");
	case KF_EC:
		return QByteArrayLiteral("EC");
	case KF_EDDSA:
		return QByteArrayLiteral("OKP");
	default:
		return QByteArray();
	}
}


QByteArray GetOpenSslGroupName(const QString& curve)
{
	if (curve == QStringLiteral("P-256")){
		return QByteArrayLiteral("prime256v1");
	}
	if (curve == QStringLiteral("P-384")){
		return QByteArrayLiteral("secp384r1");
	}
	if (curve == QStringLiteral("P-521")){
		return QByteArrayLiteral("secp521r1");
	}

	return QByteArray();
}


QString GetJwkCurve(const QByteArray& groupName)
{
	if (groupName == "prime256v1" || groupName == "P-256"){
		return QStringLiteral("P-256");
	}
	if (groupName == "secp384r1" || groupName == "P-384"){
		return QStringLiteral("P-384");
	}
	if (groupName == "secp521r1" || groupName == "P-521"){
		return QStringLiteral("P-521");
	}

	return QString();
}


int GetCoordinateSize(const QString& curve)
{
	if (curve == QStringLiteral("P-256")){
		return 32;
	}
	if (curve == QStringLiteral("P-384")){
		return 48;
	}
	if (curve == QStringLiteral("P-521")){
		return 66;
	}

	return 0;
}


void SetError(QString* errorPtr, const QString& error)
{
	if (errorPtr != nullptr){
		*errorPtr = error;
	}
}


bool ReadMember(const QJsonObject& key, const QString& name, QByteArray& value)
{
	return CJsonWebSignature::DecodeBase64Url(key.value(name).toString().toLatin1(), value) && !value.isEmpty();
}


BigNumberPtr ToBigNumber(const QByteArray& data)
{
	return BigNumberPtr(
				BN_bin2bn(reinterpret_cast<const uchar*>(data.constData()), imtbase::narrow_cast<int>(data.size()), nullptr),
				&BN_free);
}


QByteArray FromBigNumber(const BIGNUM* number, int size = 0)
{
	if (number == nullptr){
		return QByteArray();
	}

	const int length = size > 0 ? size : BN_num_bytes(number);
	QByteArray retVal(length, '\0');
	if (BN_bn2binpad(number, reinterpret_cast<uchar*>(retVal.data()), length) != length){
		return QByteArray();
	}

	return retVal;
}


KeyPtr CreateKeyFromParams(const char* typeName, int selection, OSSL_PARAM_BLD* builderPtr)
{
	KeyPtr retVal(nullptr, &EVP_PKEY_free);

	ParamsPtr params(OSSL_PARAM_BLD_to_param(builderPtr), &OSSL_PARAM_free);
	KeyContextPtr context(EVP_PKEY_CTX_new_from_name(nullptr, typeName, nullptr), &EVP_PKEY_CTX_free);
	if (!params || !context || EVP_PKEY_fromdata_init(context.get()) <= 0){
		return retVal;
	}

	EVP_PKEY* keyPtr = nullptr;
	if (EVP_PKEY_fromdata(context.get(), &keyPtr, selection, params.get()) <= 0){
		return retVal;
	}

	retVal.reset(keyPtr);

	return retVal;
}


KeyPtr CreatePublicKey(const QJsonObject& key, QString& error)
{
	KeyPtr retVal(nullptr, &EVP_PKEY_free);

	const QString keyType = key.value(QStringLiteral("kty")).toString();
	if (keyType == QStringLiteral("RSA")){
		QByteArray modulus;
		QByteArray exponent;
		if (!ReadMember(key, QStringLiteral("n"), modulus) || !ReadMember(key, QStringLiteral("e"), exponent)){
			error = QStringLiteral("The RSA key has no valid modulus or exponent");

			return retVal;
		}

		BigNumberPtr modulusNumber = ToBigNumber(modulus);
		BigNumberPtr exponentNumber = ToBigNumber(exponent);
		ParamBuilderPtr builder(OSSL_PARAM_BLD_new(), &OSSL_PARAM_BLD_free);
		if (!modulusNumber || !exponentNumber || !builder ||
					OSSL_PARAM_BLD_push_BN(builder.get(), OSSL_PKEY_PARAM_RSA_N, modulusNumber.get()) <= 0 ||
					OSSL_PARAM_BLD_push_BN(builder.get(), OSSL_PKEY_PARAM_RSA_E, exponentNumber.get()) <= 0){
			error = QStringLiteral("The RSA key cannot be read");

			return retVal;
		}

		retVal = CreateKeyFromParams("RSA", EVP_PKEY_PUBLIC_KEY, builder.get());
	}
	else if (keyType == QStringLiteral("EC")){
		const QString curve = key.value(QStringLiteral("crv")).toString();
		const QByteArray groupName = GetOpenSslGroupName(curve);
		const int coordinateSize = GetCoordinateSize(curve);

		QByteArray x;
		QByteArray y;
		if (groupName.isEmpty() || !ReadMember(key, QStringLiteral("x"), x) || !ReadMember(key, QStringLiteral("y"), y) ||
					x.size() != coordinateSize || y.size() != coordinateSize){
			error = QStringLiteral("The EC key has an unsupported curve or invalid coordinates");

			return retVal;
		}

		// Uncompressed point (SEC 1, 2.3.3)
		const QByteArray point = QByteArray(1, '\x04') + x + y;

		ParamBuilderPtr builder(OSSL_PARAM_BLD_new(), &OSSL_PARAM_BLD_free);
		if (!builder ||
					OSSL_PARAM_BLD_push_utf8_string(builder.get(), OSSL_PKEY_PARAM_GROUP_NAME, groupName.constData(), 0) <= 0 ||
					OSSL_PARAM_BLD_push_octet_string(builder.get(), OSSL_PKEY_PARAM_PUB_KEY, point.constData(), size_t(point.size())) <= 0){
			error = QStringLiteral("The EC key cannot be read");

			return retVal;
		}

		// EVP_PKEY_fromdata checks that the point is on the curve
		retVal = CreateKeyFromParams("EC", EVP_PKEY_PUBLIC_KEY, builder.get());
	}
	else if (keyType == QStringLiteral("OKP")){
		QByteArray x;
		if (key.value(QStringLiteral("crv")).toString() != QStringLiteral("Ed25519") || !ReadMember(key, QStringLiteral("x"), x)){
			error = QStringLiteral("The OKP key has an unsupported curve or no public key");

			return retVal;
		}

		retVal.reset(EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, nullptr, reinterpret_cast<const uchar*>(x.constData()), size_t(x.size())));
	}
	else{
		error = QStringLiteral("Unsupported key type '%1'").arg(keyType);

		return retVal;
	}

	if (!retVal){
		error = QStringLiteral("The %1 key cannot be read").arg(keyType);
	}

	return retVal;
}


KeyPtr ReadPrivateKey(const QByteArray& privateKeyPem)
{
	BioPtr bio(BIO_new_mem_buf(privateKeyPem.constData(), imtbase::narrow_cast<int>(privateKeyPem.size())), &BIO_free);
	if (!bio){
		return KeyPtr(nullptr, &EVP_PKEY_free);
	}

	// No password callback: an encrypted key is refused instead of asking on the console
	return KeyPtr(PEM_read_bio_PrivateKey(bio.get(), nullptr, [](char*, int, int, void*){ return 0; }, nullptr), &EVP_PKEY_free);
}


bool IsKeyOfAlgorithm(EVP_PKEY* keyPtr, const Algorithm& algorithm, QString& error)
{
	switch (algorithm.family){
	case KF_RSA:
	case KF_RSA_PSS:
		if (!EVP_PKEY_is_a(keyPtr, "RSA")){
			error = QStringLiteral("The key is not an RSA key");

			return false;
		}
		if (EVP_PKEY_get_bits(keyPtr) < s_minRsaBits){
			error = QStringLiteral("The RSA key is shorter than %1 bits").arg(s_minRsaBits);

			return false;
		}
		return true;

	case KF_EC:{
		char groupName[64] = {};
		size_t groupNameLength = 0;
		if (!EVP_PKEY_is_a(keyPtr, "EC") ||
					EVP_PKEY_get_utf8_string_param(keyPtr, OSSL_PKEY_PARAM_GROUP_NAME, groupName, sizeof(groupName), &groupNameLength) <= 0 ||
					GetJwkCurve(QByteArray(groupName, imtbase::narrow_cast<qsizetype>(groupNameLength))) != algorithm.curve){
			error = QStringLiteral("The key is not an EC key on the curve %1").arg(algorithm.curve);

			return false;
		}
		return true;
	}

	case KF_EDDSA:
		if (!EVP_PKEY_is_a(keyPtr, "ED25519")){
			error = QStringLiteral("The key is not an Ed25519 key");

			return false;
		}
		return true;

	default:
		error = QStringLiteral("Unsupported algorithm");

		return false;
	}
}


bool InitDigest(EVP_MD_CTX* digestContextPtr, EVP_PKEY* keyPtr, const Algorithm& algorithm, bool isSigning)
{
	EVP_PKEY_CTX* keyContextPtr = nullptr;
	const int initResult = isSigning ?
				EVP_DigestSignInit(digestContextPtr, &keyContextPtr, algorithm.digest, nullptr, keyPtr) :
				EVP_DigestVerifyInit(digestContextPtr, &keyContextPtr, algorithm.digest, nullptr, keyPtr);
	if (initResult <= 0){
		return false;
	}

	if (algorithm.family == KF_RSA_PSS){
		// RFC 7518, 3.5: MGF1 with the same hash, salt as long as the hash
		if (EVP_PKEY_CTX_set_rsa_padding(keyContextPtr, RSA_PKCS1_PSS_PADDING) <= 0 ||
					EVP_PKEY_CTX_set_rsa_pss_saltlen(keyContextPtr, RSA_PSS_SALTLEN_DIGEST) <= 0 ||
					EVP_PKEY_CTX_set_rsa_mgf1_md(keyContextPtr, algorithm.digest) <= 0){
			return false;
		}
	}
	else if (algorithm.family == KF_RSA){
		if (EVP_PKEY_CTX_set_rsa_padding(keyContextPtr, RSA_PKCS1_PADDING) <= 0){
			return false;
		}
	}

	return true;
}


// The ECDSA signature of a JWS is r || s of fixed size (RFC 7518, 3.4); OpenSSL uses DER
QByteArray EcRawToDer(const QByteArray& raw, int coordinateSize)
{
	if (raw.size() != 2 * coordinateSize){
		return QByteArray();
	}

	EcSignaturePtr signature(ECDSA_SIG_new(), &ECDSA_SIG_free);
	BIGNUM* rPtr = BN_bin2bn(reinterpret_cast<const uchar*>(raw.constData()), coordinateSize, nullptr);
	BIGNUM* sPtr = BN_bin2bn(reinterpret_cast<const uchar*>(raw.constData()) + coordinateSize, coordinateSize, nullptr);
	if (!signature || rPtr == nullptr || sPtr == nullptr || ECDSA_SIG_set0(signature.get(), rPtr, sPtr) <= 0){
		BN_free(rPtr);
		BN_free(sPtr);

		return QByteArray();
	}

	const int length = i2d_ECDSA_SIG(signature.get(), nullptr);
	if (length <= 0){
		return QByteArray();
	}

	QByteArray retVal(length, '\0');
	uchar* outputPtr = reinterpret_cast<uchar*>(retVal.data());
	i2d_ECDSA_SIG(signature.get(), &outputPtr);

	return retVal;
}


QByteArray EcDerToRaw(const QByteArray& der, int coordinateSize)
{
	const uchar* inputPtr = reinterpret_cast<const uchar*>(der.constData());
	EcSignaturePtr signature(d2i_ECDSA_SIG(nullptr, &inputPtr, imtbase::narrow_cast<long>(der.size())), &ECDSA_SIG_free);
	if (!signature){
		return QByteArray();
	}

	const QByteArray r = FromBigNumber(ECDSA_SIG_get0_r(signature.get()), coordinateSize);
	const QByteArray s = FromBigNumber(ECDSA_SIG_get0_s(signature.get()), coordinateSize);
	if (r.isEmpty() || s.isEmpty()){
		return QByteArray();
	}

	return r + s;
}


bool VerifySignature(EVP_PKEY* keyPtr, const Algorithm& algorithm, const QByteArray& signingInput, const QByteArray& signature)
{
	QByteArray signatureData = signature;
	if (algorithm.family == KF_EC){
		signatureData = EcRawToDer(signature, algorithm.coordinateSize);
		if (signatureData.isEmpty()){
			return false;
		}
	}

	DigestContextPtr context(EVP_MD_CTX_new(), &EVP_MD_CTX_free);
	if (!context || !InitDigest(context.get(), keyPtr, algorithm, false)){
		return false;
	}

	return EVP_DigestVerify(
				context.get(),
				reinterpret_cast<const uchar*>(signatureData.constData()),
				size_t(signatureData.size()),
				reinterpret_cast<const uchar*>(signingInput.constData()),
				size_t(signingInput.size())) == 1;
}


QByteArray ToCompactJson(const QJsonObject& object)
{
	return QJsonDocument(object).toJson(QJsonDocument::Compact);
}


} // namespace


bool CJsonWebSignature::Parse(const QByteArray& compactToken, Token& token, QString* errorPtr)
{
	token = Token();

	const QList<QByteArray> parts = compactToken.trimmed().split('.');
	if (parts.count() != 3){
		SetError(errorPtr, QStringLiteral("The token does not consist of three parts"));

		return false;
	}

	QByteArray header;
	QByteArray payload;
	if (!DecodeBase64Url(parts[0], header) || !DecodeBase64Url(parts[1], payload) || !DecodeBase64Url(parts[2], token.signature)){
		SetError(errorPtr, QStringLiteral("The token is not Base64url encoded"));

		return false;
	}

	const QJsonDocument headerDocument = QJsonDocument::fromJson(header);
	const QJsonDocument payloadDocument = QJsonDocument::fromJson(payload);
	if (!headerDocument.isObject() || !payloadDocument.isObject()){
		SetError(errorPtr, QStringLiteral("The header or the payload of the token is not a JSON object"));

		return false;
	}

	token.header = headerDocument.object();
	token.payload = payloadDocument.object();
	token.signingInput = parts[0] + '.' + parts[1];

	return true;
}


bool CJsonWebSignature::Verify(const Token& token, const QJsonArray& keys, QString* errorPtr, bool* isKeyFoundPtr)
{
	if (isKeyFoundPtr != nullptr){
		*isKeyFoundPtr = false;
	}

	const QString algorithmName = token.header.value(QStringLiteral("alg")).toString();
	const Algorithm algorithm = GetAlgorithm(algorithmName);
	if (algorithm.family == KF_NONE){
		SetError(errorPtr, QStringLiteral("The signature algorithm '%1' is not accepted").arg(algorithmName));

		return false;
	}

	// RFC 7515, 4.1.11: a critical extension the verifier does not understand makes the token invalid
	if (token.header.contains(QStringLiteral("crit"))){
		SetError(errorPtr, QStringLiteral("The token has critical header parameters"));

		return false;
	}

	const QString keyType = QString::fromLatin1(GetKeyType(algorithm.family));
	const QJsonValue keyId = token.header.value(QStringLiteral("kid"));

	QString lastError;
	for (const QJsonValue& keyValue : keys){
		const QJsonObject key = keyValue.toObject();
		if (key.value(QStringLiteral("kty")).toString() != keyType){
			continue;
		}

		const QString use = key.value(QStringLiteral("use")).toString();
		if (!use.isEmpty() && use != QStringLiteral("sig")){
			continue;
		}

		const QString keyAlgorithm = key.value(QStringLiteral("alg")).toString();
		if (!keyAlgorithm.isEmpty() && keyAlgorithm != algorithmName){
			continue;
		}

		if (!keyId.isUndefined() && key.value(QStringLiteral("kid")) != keyId){
			continue;
		}

		if (isKeyFoundPtr != nullptr){
			*isKeyFoundPtr = true;
		}

		if (VerifyWithKey(token, key, &lastError)){
			return true;
		}
	}

	SetError(errorPtr, lastError.isEmpty() ? QStringLiteral("No key of the provider fits the token") : lastError);

	return false;
}


bool CJsonWebSignature::VerifyWithKey(const Token& token, const QJsonObject& key, QString* errorPtr)
{
	const QString algorithmName = token.header.value(QStringLiteral("alg")).toString();
	const Algorithm algorithm = GetAlgorithm(algorithmName);
	if (algorithm.family == KF_NONE){
		SetError(errorPtr, QStringLiteral("The signature algorithm '%1' is not accepted").arg(algorithmName));

		return false;
	}

	QString error;
	KeyPtr keyPtr = CreatePublicKey(key, error);
	if (!keyPtr){
		SetError(errorPtr, error);

		return false;
	}

	if (!IsKeyOfAlgorithm(keyPtr.get(), algorithm, error)){
		SetError(errorPtr, error);

		return false;
	}

	if (!VerifySignature(keyPtr.get(), algorithm, token.signingInput, token.signature)){
		SetError(errorPtr, QStringLiteral("The signature of the token is invalid"));

		return false;
	}

	return true;
}


QByteArray CJsonWebSignature::Sign(const QJsonObject& header, const QJsonObject& payload, const QByteArray& privateKeyPem, QString* errorPtr)
{
	const Algorithm algorithm = GetAlgorithm(header.value(QStringLiteral("alg")).toString());
	if (algorithm.family == KF_NONE){
		SetError(errorPtr, QStringLiteral("Unsupported signature algorithm"));

		return QByteArray();
	}

	KeyPtr keyPtr = ReadPrivateKey(privateKeyPem);
	if (!keyPtr){
		SetError(errorPtr, QStringLiteral("The private key cannot be read"));

		return QByteArray();
	}

	QString error;
	if (!IsKeyOfAlgorithm(keyPtr.get(), algorithm, error)){
		SetError(errorPtr, error);

		return QByteArray();
	}

	const QByteArray signingInput = EncodeBase64Url(ToCompactJson(header)) + '.' + EncodeBase64Url(ToCompactJson(payload));

	DigestContextPtr context(EVP_MD_CTX_new(), &EVP_MD_CTX_free);
	if (!context || !InitDigest(context.get(), keyPtr.get(), algorithm, true)){
		SetError(errorPtr, QStringLiteral("The signature cannot be created"));

		return QByteArray();
	}

	const uchar* inputPtr = reinterpret_cast<const uchar*>(signingInput.constData());
	size_t signatureLength = 0;
	if (EVP_DigestSign(context.get(), nullptr, &signatureLength, inputPtr, size_t(signingInput.size())) <= 0){
		SetError(errorPtr, QStringLiteral("The signature cannot be created"));

		return QByteArray();
	}

	QByteArray signature(imtbase::narrow_cast<qsizetype>(signatureLength), '\0');
	if (EVP_DigestSign(context.get(), reinterpret_cast<uchar*>(signature.data()), &signatureLength, inputPtr, size_t(signingInput.size())) <= 0){
		SetError(errorPtr, QStringLiteral("The signature cannot be created"));

		return QByteArray();
	}

	signature.truncate(imtbase::narrow_cast<qsizetype>(signatureLength));

	if (algorithm.family == KF_EC){
		signature = EcDerToRaw(signature, algorithm.coordinateSize);
		if (signature.isEmpty()){
			SetError(errorPtr, QStringLiteral("The signature cannot be created"));

			return QByteArray();
		}
	}

	return signingInput + '.' + EncodeBase64Url(signature);
}


QJsonObject CJsonWebSignature::GetPublicKey(const QByteArray& privateKeyPem, const QByteArray& keyId, const QByteArray& algorithm)
{
	QJsonObject retVal;

	KeyPtr keyPtr = ReadPrivateKey(privateKeyPem);
	if (!keyPtr){
		return retVal;
	}

	if (EVP_PKEY_is_a(keyPtr.get(), "RSA")){
		BIGNUM* modulusPtr = nullptr;
		BIGNUM* exponentPtr = nullptr;
		const bool isRead =
					EVP_PKEY_get_bn_param(keyPtr.get(), OSSL_PKEY_PARAM_RSA_N, &modulusPtr) > 0 &&
					EVP_PKEY_get_bn_param(keyPtr.get(), OSSL_PKEY_PARAM_RSA_E, &exponentPtr) > 0;
		BigNumberPtr modulus(modulusPtr, &BN_free);
		BigNumberPtr exponent(exponentPtr, &BN_free);
		if (!isRead){
			return retVal;
		}

		retVal.insert(QStringLiteral("kty"), QStringLiteral("RSA"));
		retVal.insert(QStringLiteral("n"), QString::fromLatin1(EncodeBase64Url(FromBigNumber(modulus.get()))));
		retVal.insert(QStringLiteral("e"), QString::fromLatin1(EncodeBase64Url(FromBigNumber(exponent.get()))));
	}
	else if (EVP_PKEY_is_a(keyPtr.get(), "EC")){
		char groupName[64] = {};
		size_t groupNameLength = 0;
		BIGNUM* xPtr = nullptr;
		BIGNUM* yPtr = nullptr;
		const bool isRead =
					EVP_PKEY_get_utf8_string_param(keyPtr.get(), OSSL_PKEY_PARAM_GROUP_NAME, groupName, sizeof(groupName), &groupNameLength) > 0 &&
					EVP_PKEY_get_bn_param(keyPtr.get(), OSSL_PKEY_PARAM_EC_PUB_X, &xPtr) > 0 &&
					EVP_PKEY_get_bn_param(keyPtr.get(), OSSL_PKEY_PARAM_EC_PUB_Y, &yPtr) > 0;
		BigNumberPtr x(xPtr, &BN_free);
		BigNumberPtr y(yPtr, &BN_free);
		const QString curve = GetJwkCurve(QByteArray(groupName, imtbase::narrow_cast<qsizetype>(groupNameLength)));
		if (!isRead || curve.isEmpty()){
			return retVal;
		}

		const int coordinateSize = GetCoordinateSize(curve);
		retVal.insert(QStringLiteral("kty"), QStringLiteral("EC"));
		retVal.insert(QStringLiteral("crv"), curve);
		retVal.insert(QStringLiteral("x"), QString::fromLatin1(EncodeBase64Url(FromBigNumber(x.get(), coordinateSize))));
		retVal.insert(QStringLiteral("y"), QString::fromLatin1(EncodeBase64Url(FromBigNumber(y.get(), coordinateSize))));
	}
	else if (EVP_PKEY_is_a(keyPtr.get(), "ED25519")){
		size_t length = 0;
		if (EVP_PKEY_get_raw_public_key(keyPtr.get(), nullptr, &length) <= 0){
			return retVal;
		}

		QByteArray publicKey(imtbase::narrow_cast<qsizetype>(length), '\0');
		if (EVP_PKEY_get_raw_public_key(keyPtr.get(), reinterpret_cast<uchar*>(publicKey.data()), &length) <= 0){
			return retVal;
		}

		retVal.insert(QStringLiteral("kty"), QStringLiteral("OKP"));
		retVal.insert(QStringLiteral("crv"), QStringLiteral("Ed25519"));
		retVal.insert(QStringLiteral("x"), QString::fromLatin1(EncodeBase64Url(publicKey)));
	}
	else{
		return retVal;
	}

	retVal.insert(QStringLiteral("use"), QStringLiteral("sig"));
	if (!keyId.isEmpty()){
		retVal.insert(QStringLiteral("kid"), QString::fromLatin1(keyId));
	}
	if (!algorithm.isEmpty()){
		retVal.insert(QStringLiteral("alg"), QString::fromLatin1(algorithm));
	}

	return retVal;
}


QByteArray CJsonWebSignature::GenerateRsaPrivateKey(int bits)
{
	if (bits < s_minRsaBits){
		return QByteArray();
	}

	KeyPtr keyPtr(EVP_RSA_gen(uint(bits)), &EVP_PKEY_free);
	BioPtr bio(BIO_new(BIO_s_mem()), &BIO_free);
	if (!keyPtr || !bio || PEM_write_bio_PrivateKey(bio.get(), keyPtr.get(), nullptr, nullptr, 0, nullptr, nullptr) <= 0){
		return QByteArray();
	}

	char* dataPtr = nullptr;
	const long length = BIO_get_mem_data(bio.get(), &dataPtr);

	return QByteArray(dataPtr, imtbase::narrow_cast<qsizetype>(length));
}


QByteArray CJsonWebSignature::GetKeyThumbprint(const QJsonObject& publicKey)
{
	// RFC 7638, 3.2: the required members in lexicographic order, no white space
	const QString keyType = publicKey.value(QStringLiteral("kty")).toString();

	QStringList members;
	if (keyType == QStringLiteral("RSA")){
		members << QStringLiteral("e") << QStringLiteral("kty") << QStringLiteral("n");
	}
	else if (keyType == QStringLiteral("EC")){
		members << QStringLiteral("crv") << QStringLiteral("kty") << QStringLiteral("x") << QStringLiteral("y");
	}
	else if (keyType == QStringLiteral("OKP")){
		members << QStringLiteral("crv") << QStringLiteral("kty") << QStringLiteral("x");
	}
	else{
		return QByteArray();
	}

	// QJsonObject keeps its keys sorted, so the compact JSON has the order of RFC 7638
	QJsonObject requiredMembers;
	for (const QString& member : members){
		const QString value = publicKey.value(member).toString();
		if (value.isEmpty()){
			return QByteArray();
		}

		requiredMembers.insert(member, value);
	}

	return EncodeBase64Url(QCryptographicHash::hash(ToCompactJson(requiredMembers), QCryptographicHash::Sha256));
}


QByteArray CJsonWebSignature::EncodeBase64Url(const QByteArray& data)
{
	return data.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
}


bool CJsonWebSignature::DecodeBase64Url(const QByteArray& text, QByteArray& data)
{
	const QByteArray::FromBase64Result result = QByteArray::fromBase64Encoding(
				text, QByteArray::Base64UrlEncoding | QByteArray::AbortOnBase64DecodingErrors);
	if (!result){
		data.clear();

		return false;
	}

	data = result.decoded;

	return true;
}


} // namespace imtcrypt


