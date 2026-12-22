// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtcrypt/CTotp.h>


// Qt includes
#include <QtCore/QUrl>
#include <QtCore/QUrlQuery>

// OpenSSL includes
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>


namespace imtcrypt
{


namespace
{


const char s_base32Alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";


} // anonymous namespace


QByteArray CTotp::GenerateSecret()
{
	QByteArray secret(SECRET_SIZE, Qt::Uninitialized);
	if (RAND_bytes(reinterpret_cast<unsigned char*>(secret.data()), SECRET_SIZE) != 1){
		return QByteArray();
	}

	return secret;
}


QByteArray CTotp::EncodeBase32(const QByteArray& data)
{
	QByteArray retVal;
	retVal.reserve((data.size() * 8 + 4) / 5);

	quint32 buffer = 0;
	int bitCount = 0;
	for (const char byte : data){
		buffer = (buffer << 8) | quint8(byte);
		bitCount += 8;
		while (bitCount >= 5){
			retVal.append(s_base32Alphabet[(buffer >> (bitCount - 5)) & 0x1f]);
			bitCount -= 5;
		}
	}

	if (bitCount > 0){
		retVal.append(s_base32Alphabet[(buffer << (5 - bitCount)) & 0x1f]);
	}

	return retVal;
}


bool CTotp::DecodeBase32(const QByteArray& text, QByteArray& data)
{
	data.clear();

	quint32 buffer = 0;
	int bitCount = 0;
	for (const char character : text){
		if (character == ' ' || character == '=' || character == '-'){
			continue;
		}

		const char upper = (character >= 'a' && character <= 'z') ? char(character - 'a' + 'A') : character;
		int value = -1;
		if (upper >= 'A' && upper <= 'Z'){
			value = upper - 'A';
		}
		else if (upper >= '2' && upper <= '7'){
			value = upper - '2' + 26;
		}

		if (value < 0){
			data.clear();
			return false;
		}

		buffer = (buffer << 5) | quint32(value);
		bitCount += 5;
		if (bitCount >= 8){
			data.append(char((buffer >> (bitCount - 8)) & 0xff));
			bitCount -= 8;
		}
	}

	return true;
}


QByteArray CTotp::ComputeCode(const QByteArray& secret, quint64 counter)
{
	if (secret.isEmpty()){
		return QByteArray();
	}

	unsigned char message[8];
	for (int index = 7; index >= 0; --index){
		message[index] = static_cast<unsigned char>(counter & 0xff);
		counter >>= 8;
	}

	unsigned char digest[EVP_MAX_MD_SIZE];
	unsigned int digestSize = 0;
	if (HMAC(EVP_sha1(), secret.constData(), int(secret.size()), message, sizeof(message), digest, &digestSize) == nullptr || digestSize < 20){
		return QByteArray();
	}

	// Dynamic truncation (RFC 4226, 5.3)
	const int offset = digest[digestSize - 1] & 0x0f;
	const quint32 binary = (quint32(digest[offset] & 0x7f) << 24)
				| (quint32(digest[offset + 1]) << 16)
				| (quint32(digest[offset + 2]) << 8)
				| quint32(digest[offset + 3]);

	quint32 modulus = 1;
	for (int index = 0; index < DIGITS; ++index){
		modulus *= 10;
	}

	return QByteArray::number(binary % modulus).rightJustified(DIGITS, '0');
}


qint64 CTotp::GetTimeStep(qint64 unixTime)
{
	return (unixTime >= 0) ? unixTime / PERIOD : -1;
}


bool CTotp::VerifyCode(
			const QByteArray& secret,
			const QByteArray& code,
			qint64 unixTime,
			int window,
			qint64 lastUsedStep,
			qint64& matchedStep)
{
	QByteArray normalizedCode = code;
	normalizedCode.replace(' ', QByteArray());
	if (normalizedCode.size() != DIGITS || secret.isEmpty()){
		return false;
	}

	for (const char character : normalizedCode){
		if (character < '0' || character > '9'){
			return false;
		}
	}

	const qint64 currentStep = GetTimeStep(unixTime);
	if (currentStep < 0){
		return false;
	}

	// Every step of the window is computed and compared, so the time does not tell which one matched
	bool isMatched = false;
	for (qint64 step = currentStep - window; step <= currentStep + window; ++step){
		if (step < 0){
			continue;
		}

		const QByteArray expectedCode = ComputeCode(secret, quint64(step));
		const bool isEqual = expectedCode.size() == normalizedCode.size()
					&& CRYPTO_memcmp(expectedCode.constData(), normalizedCode.constData(), size_t(expectedCode.size())) == 0;
		if (isEqual && step > lastUsedStep && !isMatched){
			isMatched = true;
			matchedStep = step;
		}
	}

	return isMatched;
}


QString CTotp::CreateOtpAuthUri(const QString& issuer, const QString& accountName, const QByteArray& secret)
{
	const QString label = QString::fromUtf8(QUrl::toPercentEncoding(issuer)) + QLatin1Char(':') + QString::fromUtf8(QUrl::toPercentEncoding(accountName));

	QUrlQuery query;
	query.addQueryItem(QStringLiteral("secret"), QString::fromLatin1(EncodeBase32(secret)));
	query.addQueryItem(QStringLiteral("issuer"), QString::fromUtf8(QUrl::toPercentEncoding(issuer)));
	query.addQueryItem(QStringLiteral("algorithm"), QStringLiteral("SHA1"));
	query.addQueryItem(QStringLiteral("digits"), QString::number(DIGITS));
	query.addQueryItem(QStringLiteral("period"), QString::number(PERIOD));

	return QStringLiteral("otpauth://totp/%1?%2").arg(label, query.toString(QUrl::FullyEncoded));
}


} // namespace imtcrypt


