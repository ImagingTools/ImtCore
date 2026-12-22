// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QByteArrayList>
#include <QtCore/QString>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtcrypt
{


/**
	Administration of a secret store: status, recovery of the master key and its rotation.
	For administrators only (command line tool, maintenance); never for ordinary requests.

	\ingroup Cryptography
*/
class ISecretStoreMaintenance: virtual public istd::IPolymorphic
{
public:
	struct Status
	{
		/// The store file could be read
		bool isReadable = false;
		int secretCount = 0;
		/// The master key is there and can be used
		bool isKeyAvailable = false;
		/// There is no master key yet (an empty store gets one with the first secret)
		bool isKeyMissing = false;
		/// ID of the current master key; empty if it is not available
		QByteArray keyId;
		/// IDs of other master keys some stored secrets were encrypted with
		QByteArrayList foreignKeyIds;
		/// How the master key is protected
		QString keyProtection;
		/// Description of the first problem found; empty if the store is usable
		QString problem;
	};

	virtual Status GetStatus() const = 0;

	/**
		Recovery file of the current master key, encrypted under \c passphrase (see CMasterKeyRecovery).
	*/
	virtual bool ExportRecovery(const QByteArray& passphrase, QByteArray& recoveryDocument, QString& errorMessage) const = 0;

	/**
		Restore the master key from a recovery file, e.g. on a new machine. Refused if a master key exists or the
		key of the file is not the one the stored secrets were encrypted with.
	*/
	virtual bool ImportRecovery(const QByteArray& recoveryDocument, const QByteArray& passphrase, QString& errorMessage) = 0;

	/**
		Replace the master key by a new one and wrap all data keys again. The values stay as they are.
		A rotation interrupted by a crash is finished on the next use of the store.
		Recovery files of the old key are of no use afterwards: export a new one.
	*/
	virtual bool RotateMasterKey(QByteArray& newKeyId, QString& errorMessage) = 0;
};


} // namespace imtcrypt


