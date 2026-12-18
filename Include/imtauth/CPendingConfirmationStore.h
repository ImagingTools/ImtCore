// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QHash>
#include <QtCore/QMutex>

// ImtCore includes
#include <imtauth/IPendingConfirmationStore.h>


namespace imtauth
{


/**
	In-memory implementation of the store of the data that waits for a confirmation code.

	The data is lost with the process, like the code it waits for is not: a code that outlives the process confirms nothing.
*/
class CPendingConfirmationStore: virtual public IPendingConfirmationStore
{
public:
	// reimplemented (imtauth::IPendingConfirmationStore)
	virtual void Put(
				const QByteArray& key,
				const QByteArray& groupId,
				const QVariant& value,
				qint64 expiresAtMs) override;
	virtual bool Find(const QByteArray& key, QVariant& value) const override;
	virtual bool Remove(const QByteArray& key, const QVariant& expectedValue = QVariant()) override;
	virtual void RemoveGroup(const QByteArray& groupId) override;

private:
	struct Entry
	{
		QByteArray groupId;
		QVariant value;
		qint64 expiresAtMs = 0;
	};

	/// Drops the expired entries; the lock is held. Scans only when an entry may have expired.
	void PruneExpired(qint64 nowMs) const;
	void RemoveGroupEntry(const QByteArray& groupId) const;
	void RemoveEntry(const QByteArray& key) const;

private:
	mutable QMutex m_mutex;
	mutable QHash<QByteArray, Entry> m_entries;
	/// group -> key of its entry
	mutable QHash<QByteArray, QByteArray> m_keysOfGroups;
	/// No entry expires before this time
	mutable qint64 m_nextExpiryMs = 0;
};


} // namespace imtauth

