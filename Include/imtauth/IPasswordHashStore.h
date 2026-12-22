// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtauth
{


/**
	Storage-level renewal of a password hash: a verified hash is replaced by a new hash of the same password.
	The replacement is atomic and touches only the stored hash values, without creating a new revision of the user.
	Every occurrence of exactly the given hash in the stored data of the user is replaced, in the current state and in
	all retained revisions and password histories, so no verifier of the older format of the same password stays
	behind. A concurrent change of the user is not overwritten: if the hash was changed in between, only its remembered
	occurrences are replaced, which are verifiers of the same password.
*/
class IPasswordHashStore: virtual public istd::IPolymorphic
{
public:
	/**
		Replace a stored password hash of a user by a new hash of the same password.
		\param userObjectId	ID of the user object in the user collection.
		\param oldHash		The stored hash that was verified against the password.
		\param newHash		A new hash of the same password.
		\return \c true if the replacement was executed.
	*/
	virtual bool ReplacePasswordHash(const QByteArray& userObjectId, const QByteArray& oldHash, const QByteArray& newHash) const = 0;
};


} // namespace imtauth


