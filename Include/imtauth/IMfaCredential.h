// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>
#include <QtCore/QDateTime>

// ACF includes
#include <iser/ISerializable.h>


namespace imtauth
{


/**
	Second factor of a user: the encrypted secret of the one-time passwords (TOTP) and the hashes of the unused
	recovery codes. Stored under the object ID of the user.

	\ingroup Authentication
*/
class IMfaCredential: virtual public iser::ISerializable
{
public:
	/// Object ID of the user
	virtual QByteArray GetUserId() const = 0;
	virtual void SetUserId(const QByteArray& userId) = 0;

	/// Secret encrypted with the key of the server (imtcrypt::CAuthenticatedEncryption)
	virtual QByteArray GetEncryptedSecret() const = 0;
	virtual void SetEncryptedSecret(const QByteArray& encryptedSecret) = 0;

	virtual QDateTime GetEnrolledAt() const = 0;
	virtual void SetEnrolledAt(const QDateTime& enrolledAt) = 0;

	/// Time step of the last accepted code: a code is accepted once
	virtual qint64 GetLastUsedStep() const = 0;
	virtual void SetLastUsedStep(qint64 step) = 0;

	/// Hashes of the unused recovery codes (imtcrypt::CRecoveryCodes)
	virtual QByteArrayList GetRecoveryCodeHashes() const = 0;
	virtual void SetRecoveryCodeHashes(const QByteArrayList& hashes) = 0;

	/// Revision of the stored state, raised by every update, so an update applies to the state it was made from only
	virtual qint64 GetRevision() const = 0;
	virtual void SetRevision(qint64 revision) = 0;
};


} // namespace imtauth


