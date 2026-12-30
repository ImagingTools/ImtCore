// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CExternalLoginRecordStore.h>


// Qt includes
#include <QtCore/QMutexLocker>

// ImtCore includes
#include <imtauth/CollectionSelection.h>


namespace imtauth
{


// public methods

void CExternalLoginRecordStore::SetCollection(imtbase::IObjectCollection* collectionPtr)
{
	m_collectionPtr = collectionPtr;
}


bool CExternalLoginRecordStore::IsShared() const
{
	return m_collectionPtr != nullptr;
}


bool CExternalLoginRecordStore::Insert(const CExternalLoginRecord& record)
{
	if (record.GetId().isEmpty()){
		return false;
	}

	if (m_collectionPtr != nullptr){
		return m_collectionPtr->InsertNewObject(
					QByteArrayLiteral("ExternalLoginRecord"),
					QString::fromUtf8(record.GetKind()),
					QString(),
					&record,
					record.GetId()) == record.GetId();
	}

	QMutexLocker locker(&m_mutex);
	if (m_records.contains(record.GetId())){
		return false;
	}

	m_records.insert(record.GetId(), record);

	return true;
}


bool CExternalLoginRecordStore::Update(const CExternalLoginRecord& record)
{
	if (m_collectionPtr != nullptr){
		return m_collectionPtr->SetObjectData(record.GetId(), record);
	}

	QMutexLocker locker(&m_mutex);
	if (!m_records.contains(record.GetId())){
		return false;
	}

	m_records.insert(record.GetId(), record);

	return true;
}


bool CExternalLoginRecordStore::Get(const QByteArray& id, CExternalLoginRecord& record, bool* isReadPtr) const
{
	if (isReadPtr != nullptr){
		*isReadPtr = true;
	}

	if (id.isEmpty() || !ReadRecord(id, record, isReadPtr)){
		return false;
	}

	return !IsExpired(record);
}


bool CExternalLoginRecordStore::Take(const QByteArray& id, CExternalLoginRecord& record)
{
	if (id.isEmpty()){
		return false;
	}

	if (m_collectionPtr == nullptr){
		QMutexLocker locker(&m_mutex);

		auto recordIter = m_records.find(id);
		if (recordIter == m_records.end()){
			return false;
		}

		record = *recordIter;
		m_records.erase(recordIter);

		return !IsExpired(record);
	}

	if (!ReadRecord(id, record, nullptr)){
		return false;
	}

	// Removed before it is used: a second read finds nothing. Two instances reading the row at the same moment
	// could both get it; the provider accepts its authorization code once, so only one of them completes the sign-in.
	if (!m_collectionPtr->RemoveElements(QByteArrayList() << id)){
		return false;
	}

	return !IsExpired(record);
}


CExternalLoginRecordStore::Records CExternalLoginRecordStore::FindByLookupKey(const QByteArray& kind, const QByteArray& lookupKey, bool* isReadPtr) const
{
	if (isReadPtr != nullptr){
		*isReadPtr = true;
	}

	Records retVal;
	if (lookupKey.isEmpty()){
		return retVal;
	}

	if (m_collectionPtr == nullptr){
		QMutexLocker locker(&m_mutex);

		for (const CExternalLoginRecord& record : m_records){
			if (record.GetKind() == kind && record.GetLookupKey() == lookupKey && !IsExpired(record)){
				retVal.append(record);
			}
		}

		return retVal;
	}

	imtbase::IComplexCollectionFilter::FilterExpression expression = CollectionSelection::ColumnEquals("LookupKey", lookupKey);
	expression.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter("Kind", QString::fromUtf8(kind));

	bool isRead = true;
	const QByteArrayList ids = SelectIds(expression, &isRead);
	for (const QByteArray& id : ids){
		CExternalLoginRecord record;
		bool isRecordRead = true;
		if (!ReadRecord(id, record, &isRecordRead)){
			// Removed meanwhile is not an error, a row that cannot be read is
			if (!isRecordRead){
				isRead = false;
			}

			continue;
		}

		// A collection that does not know the filter returns every row
		if (record.GetKind() == kind && record.GetLookupKey() == lookupKey && !IsExpired(record)){
			retVal.append(record);
		}
	}

	if (isReadPtr != nullptr){
		*isReadPtr = isRead;
	}

	return retVal;
}


bool CExternalLoginRecordStore::Remove(const QByteArray& id)
{
	if (m_collectionPtr != nullptr){
		return m_collectionPtr->RemoveElements(QByteArrayList() << id);
	}

	QMutexLocker locker(&m_mutex);

	return m_records.remove(id) > 0;
}


int CExternalLoginRecordStore::GetCount(const QByteArray& kind) const
{
	if (m_collectionPtr != nullptr){
		imtbase::IComplexCollectionFilter::FilterExpression expression = CollectionSelection::ColumnEquals("Kind", kind);
		expression.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter(
					"ExpiresAt",
					QString::fromLatin1(FormatTime(QDateTime::currentDateTimeUtc())),
					imtbase::IComplexCollectionFilter::FO_GREATER);

		bool isRead = true;
		const QByteArrayList ids = SelectIds(expression, &isRead);

		return isRead ? int(ids.count()) : -1;
	}

	QMutexLocker locker(&m_mutex);

	int retVal = 0;
	for (const CExternalLoginRecord& record : m_records){
		if (record.GetKind() == kind && !IsExpired(record)){
			++retVal;
		}
	}

	return retVal;
}


void CExternalLoginRecordStore::RemoveExpired(const QByteArray& kind)
{
	if (m_collectionPtr != nullptr){
		imtbase::IComplexCollectionFilter::FilterExpression expression = CollectionSelection::ColumnEquals("Kind", kind);
		expression.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter(
					"ExpiresAt",
					QString::fromLatin1(FormatTime(QDateTime::currentDateTimeUtc())),
					imtbase::IComplexCollectionFilter::FO_LESS);

		bool isRead = true;
		const QByteArrayList ids = SelectIds(expression, &isRead);

		QByteArrayList expiredIds;
		for (const QByteArray& id : ids){
			CExternalLoginRecord record;
			// Only rows read as expired are removed, a collection ignoring the filter returns live rows too
			if (ReadRecord(id, record, nullptr) && record.GetKind() == kind && IsExpired(record)){
				expiredIds.append(id);
			}
		}

		if (!expiredIds.isEmpty()){
			m_collectionPtr->RemoveElements(expiredIds);
		}

		return;
	}

	QMutexLocker locker(&m_mutex);

	for (auto recordIter = m_records.begin(); recordIter != m_records.end();){
		if (recordIter->GetKind() == kind && IsExpired(*recordIter)){
			recordIter = m_records.erase(recordIter);
		}
		else{
			++recordIter;
		}
	}
}


QByteArray CExternalLoginRecordStore::FormatTime(const QDateTime& time)
{
	return time.toUTC().toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss.zzzZ")).toLatin1();
}


// private methods

bool CExternalLoginRecordStore::IsExpired(const CExternalLoginRecord& record) const
{
	return !record.GetExpiresAt().isValid() || record.GetExpiresAt() <= QDateTime::currentDateTimeUtc();
}


bool CExternalLoginRecordStore::ReadRecord(const QByteArray& id, CExternalLoginRecord& record, bool* isReadPtr) const
{
	if (isReadPtr != nullptr){
		*isReadPtr = true;
	}

	if (m_collectionPtr == nullptr){
		QMutexLocker locker(&m_mutex);

		auto recordIter = m_records.constFind(id);
		if (recordIter == m_records.constEnd()){
			return false;
		}

		record = *recordIter;

		return true;
	}

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!m_collectionPtr->GetObjectData(id, dataPtr)){
		// Missing is not a failed read: a failed read of an existing row is reported by the selection
		return false;
	}

	const CExternalLoginRecord* recordPtr = dynamic_cast<const CExternalLoginRecord*>(dataPtr.GetPtr());
	if (recordPtr == nullptr || recordPtr->GetId() != id){
		if (isReadPtr != nullptr){
			*isReadPtr = false;
		}

		return false;
	}

	record.CopyFrom(*recordPtr);

	return true;
}


QByteArrayList CExternalLoginRecordStore::SelectIds(const imtbase::IComplexCollectionFilter::FilterExpression& expression, bool* isReadPtr) const
{
	return CollectionSelection::SelectIds(*m_collectionPtr, expression, QByteArrayList() << "Kind" << "LookupKey" << "ExpiresAt", isReadPtr);
}


} // namespace imtauth


