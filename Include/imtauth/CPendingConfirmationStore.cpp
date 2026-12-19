// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CPendingConfirmationStore.h>


// Qt includes
#include <QtCore/QDateTime>


namespace imtauth
{


// public methods

// reimplemented (imtauth::IPendingConfirmationStore)

void CPendingConfirmationStore::Put(
			const QByteArray& key,
			const QByteArray& groupId,
			const QVariant& value,
			qint64 expiresAtMs)
{
	QMutexLocker locker(&m_mutex);

	PruneExpired(QDateTime::currentMSecsSinceEpoch());

	RemoveEntry(key);

	if (!groupId.isEmpty()){
		RemoveGroupEntry(groupId);

		m_keysOfGroups.insert(groupId, key);
	}

	Entry entry;
	entry.groupId = groupId;
	entry.value = value;
	entry.expiresAtMs = expiresAtMs;
	m_entries.insert(key, entry);

	if (expiresAtMs > 0 && (m_nextExpiryMs <= 0 || expiresAtMs < m_nextExpiryMs)){
		m_nextExpiryMs = expiresAtMs;
	}
}


bool CPendingConfirmationStore::Find(const QByteArray& key, QVariant& value) const
{
	QMutexLocker locker(&m_mutex);

	const auto entryIter = m_entries.constFind(key);
	if (entryIter == m_entries.cend()){
		return false;
	}

	if (entryIter->expiresAtMs > 0 && entryIter->expiresAtMs <= QDateTime::currentMSecsSinceEpoch()){
		return false;
	}

	value = entryIter->value;

	return true;
}


bool CPendingConfirmationStore::Remove(const QByteArray& key, const QVariant& expectedValue)
{
	QMutexLocker locker(&m_mutex);

	const auto entryIter = m_entries.constFind(key);
	if (entryIter == m_entries.cend()){
		return false;
	}

	if (expectedValue.isValid() && entryIter->value != expectedValue){
		return false;
	}

	RemoveEntry(key);

	return true;
}


void CPendingConfirmationStore::RemoveGroup(const QByteArray& groupId)
{
	QMutexLocker locker(&m_mutex);

	RemoveGroupEntry(groupId);
}


// private methods

void CPendingConfirmationStore::PruneExpired(qint64 nowMs) const
{
	if (m_nextExpiryMs <= 0 || nowMs < m_nextExpiryMs){
		return;
	}

	m_nextExpiryMs = 0;

	QList<QByteArray> expiredKeys;
	for (auto iter = m_entries.cbegin(); iter != m_entries.cend(); ++iter){
		const qint64 expiresAtMs = iter->expiresAtMs;
		if (expiresAtMs <= 0){
			continue;
		}

		if (expiresAtMs <= nowMs){
			expiredKeys << iter.key();

			continue;
		}

		if (m_nextExpiryMs <= 0 || expiresAtMs < m_nextExpiryMs){
			m_nextExpiryMs = expiresAtMs;
		}
	}

	for (const QByteArray& key : std::as_const(expiredKeys)){
		RemoveEntry(key);
	}
}


void CPendingConfirmationStore::RemoveGroupEntry(const QByteArray& groupId) const
{
	// A copy: removing the entry removes the group from the index
	const QByteArray key = m_keysOfGroups.value(groupId);
	if (!key.isEmpty()){
		RemoveEntry(key);
	}
}


void CPendingConfirmationStore::RemoveEntry(const QByteArray& key) const
{
	const auto entryIter = m_entries.constFind(key);
	if (entryIter == m_entries.cend()){
		return;
	}

	const QByteArray groupId = entryIter->groupId;
	if (m_keysOfGroups.value(groupId) == key){
		m_keysOfGroups.remove(groupId);
	}

	m_entries.remove(key);
}


} // namespace imtauth

