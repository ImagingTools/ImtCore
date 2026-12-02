// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtauth
{


class IMfaCredential;


/**
	Atomic update of a stored second factor, so a code is used once even by servers sharing the storage.

	\ingroup Authentication
*/
class IMfaCredentialPersistence: virtual public istd::IPolymorphic
{
public:
	enum UpdateResult
	{
		/// The stored second factor was replaced
		UR_UPDATED,
		/// The stored second factor has another revision (changed or removed meanwhile): nothing was written
		UR_CONFLICT,
		/// The storage could not be written
		UR_FAILED
	};

	/**
		Replace the stored second factor of the user, only if it still has the revision \c expectedRevision.
		The stored second factor gets the revision of \c credential.
	*/
	virtual UpdateResult UpdateCredential(const QByteArray& userObjectId, qint64 expectedRevision, const IMfaCredential& credential) = 0;
};


} // namespace imtauth


