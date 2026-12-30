// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <istd/IPolymorphic.h>

// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QVariant>


namespace imtauth
{


/**
	Short-lived data that waits for a confirmation code: a registration that waits for the code sent to its e-mail, a new e-mail that waits for its code.

	A server creates its request handlers once per worker thread, and a request goes to any free worker. What one request leaves for the next
	one cannot stay in a handler, because the next request may be served by another worker. It lives in one component shared by all workers,
	which the handlers take by a reference, like the rate limiter of a server. All methods are thread-safe.
*/
class IPendingConfirmationStore: virtual public istd::IPolymorphic
{
public:
	/**
		Keeps the value under the key until expiresAtMs (milliseconds since the epoch, 0 for no limit).
		The other entries of the same group are removed, so a group holds its latest entry only.
	*/
	virtual void Put(
				const QByteArray& key,
				const QByteArray& groupId,
				const QVariant& value,
				qint64 expiresAtMs) = 0;

	/**
		Gets the value of the key. An expired entry is not found.
	*/
	virtual bool Find(const QByteArray& key, QVariant& value) const = 0;

	/**
		Removes the entry of the key. With a valid expected value the entry is removed only while it holds that value.
		\return \c true if an entry was removed.
	*/
	virtual bool Remove(const QByteArray& key, const QVariant& expectedValue = QVariant()) = 0;

	/**
		Removes all the entries of the group.
	*/
	virtual void RemoveGroup(const QByteArray& groupId) = 0;
};


} // namespace imtauth

