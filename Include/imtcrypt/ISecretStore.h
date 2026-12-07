// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QByteArrayList>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtcrypt
{


/**
	Store of named secrets of an application: passwords of the database, the mail server or LDAP, API keys and
	similar. Settings and configuration keep only the name (for example "smtp/password"), never the secret.

	A name has 1 to 128 characters: letters, digits and . _ - /

	\ingroup Cryptography
*/
class ISecretStore: virtual public istd::IPolymorphic
{
public:
	enum ReadResult
	{
		/// The secret was read
		RR_FOUND,
		/// The store was read and holds no secret of this name
		RR_NOT_FOUND,
		/// The store or its key cannot be read, or the stored value is damaged: says nothing about the secret
		RR_UNAVAILABLE
	};

	virtual ReadResult GetSecret(const QByteArray& name, QByteArray& secret) const = 0;

	/**
		Store a new secret or replace one.
		\return False if the name is not valid or the store or its key is not usable; nothing is changed then.
	*/
	virtual bool SetSecret(const QByteArray& name, const QByteArray& secret) = 0;

	/**
		Store a secret only if the store holds none of this name, in one step for all processes sharing the store
		(e.g. a key created on first use, which must never be replaced by another one).
		\return False if a secret of this name exists, the name is not valid or the store is not usable.
	*/
	virtual bool AddSecret(const QByteArray& name, const QByteArray& secret) = 0;

	/**
		\return True also if there was no secret of this name.
	*/
	virtual bool RemoveSecret(const QByteArray& name) = 0;

	/**
		\param isReadPtr	Set to false if the store could not be read; the list is empty then.
	*/
	virtual QByteArrayList GetSecretNames(bool* isReadPtr = nullptr) const = 0;
};


} // namespace imtcrypt


