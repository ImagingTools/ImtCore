// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>


namespace imtcrypt
{


/**
	One-time recovery codes of a second factor: ten random codes of 10 Base32 characters (50 bits) in the form
	XXXXX-XXXXX, stored as salted PBKDF2-HMAC-SHA256 hashes.

	\ingroup Cryptography
*/
class CRecoveryCodes
{
public:
	enum
	{
		CODE_COUNT = 10,
		CODE_LENGTH = 10,
		ITERATIONS = 20000
	};

	/**
		New codes, or an empty list if no random bytes were available.
	*/
	static QByteArrayList GenerateCodes(int count = CODE_COUNT);

	/**
		The code without separators and spaces, upper case.
	*/
	static QByteArray NormalizeCode(const QByteArray& code);

	/**
		Stored form of a code: <salt hex>$<hash hex>. Empty on an error.
	*/
	static QByteArray HashCode(const QByteArray& code);

	/**
		Whether a code matches a stored form; constant-time comparison.
	*/
	static bool VerifyCode(const QByteArray& code, const QByteArray& storedHash);
};


} // namespace imtcrypt


