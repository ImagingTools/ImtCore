// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QString>


namespace imtcrypt
{


/**
	Time-based one-time passwords (TOTP, RFC 6238) on HMAC-SHA1 with 6 digits and steps of 30 seconds, the
	parameters every authenticator app supports. The secret is shown to the user in Base32 (RFC 4648).

	\ingroup Cryptography
*/
class CTotp
{
public:
	enum
	{
		SECRET_SIZE = 20,
		DIGITS = 6,
		PERIOD = 30
	};

	/**
		A new random secret (SECRET_SIZE bytes), or empty if no random bytes were available.
	*/
	static QByteArray GenerateSecret();

	/**
		Base32 without padding, upper case.
	*/
	static QByteArray EncodeBase32(const QByteArray& data);

	/**
		Decode Base32; case, spaces and padding are ignored.
	*/
	static bool DecodeBase32(const QByteArray& text, QByteArray& data);

	/**
		HOTP code (RFC 4226) of a counter, DIGITS digits with leading zeros. Empty if the secret is empty.
	*/
	static QByteArray ComputeCode(const QByteArray& secret, quint64 counter);

	/**
		Time step of a Unix time in seconds.
	*/
	static qint64 GetTimeStep(qint64 unixTime);

	/**
		Verify a code against the steps from \c window before to \c window after the step of \c unixTime.
		Only steps after \c lastUsedStep match, so a code is accepted once (RFC 6238, 5.2).
		The code may contain spaces. The comparison takes the same time for every code.
		\param matchedStep	The step of the matching code.
	*/
	static bool VerifyCode(
				const QByteArray& secret,
				const QByteArray& code,
				qint64 unixTime,
				int window,
				qint64 lastUsedStep,
				qint64& matchedStep);

	/**
		The otpauth URI an authenticator app reads, mostly from a QR code.
	*/
	static QString CreateOtpAuthUri(const QString& issuer, const QString& accountName, const QByteArray& secret);
};


} // namespace imtcrypt


