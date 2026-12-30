// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QList>
#include <QtCore/QMap>
#include <QtCore/QMutex>

// ImtCore includes
#include <imtbase/IComplexCollectionFilter.h>
#include <imtbase/IObjectCollection.h>
#include <imtauth/CExternalLoginRecord.h>


namespace imtauth
{


/**
	Records of the external sign-in in the memory of the process or, when a collection is set, in a collection
	shared by the instances of a server (table ExternalLoginRecords).
	Expired records are not returned and are removed by RemoveExpired.
	\ingroup Authorization
*/
class CExternalLoginRecordStore
{
public:
	typedef QList<CExternalLoginRecord> Records;

	/**
		\param collectionPtr	Collection of the records, nullptr to keep them in memory.
	*/
	void SetCollection(imtbase::IObjectCollection* collectionPtr);
	bool IsShared() const;

	bool Insert(const CExternalLoginRecord& record);
	bool Update(const CExternalLoginRecord& record);

	/**
		Read a record that has not expired.
		\param isReadPtr	[optional] False when the store could not be read, so a missing record says nothing.
	*/
	bool Get(const QByteArray& id, CExternalLoginRecord& record, bool* isReadPtr = nullptr) const;

	/**
		Read and remove a record. In memory only one caller gets it; in a shared collection two instances reading
		it at the same moment may both get it (see the implementation).
	*/
	bool Take(const QByteArray& id, CExternalLoginRecord& record);

	/**
		Records of a kind with a lookup key, expired ones left out.
	*/
	Records FindByLookupKey(const QByteArray& kind, const QByteArray& lookupKey, bool* isReadPtr = nullptr) const;

	bool Remove(const QByteArray& id);

	/**
		Number of records of a kind that have not expired; -1 if it cannot be read.
	*/
	int GetCount(const QByteArray& kind) const;

	/**
		Remove the expired records of a kind.
	*/
	void RemoveExpired(const QByteArray& kind);

	/**
		Text of an expiration time as stored in the column ExpiresAt: UTC, fixed width, so it sorts like the time.
	*/
	static QByteArray FormatTime(const QDateTime& time);

private:
	bool IsExpired(const CExternalLoginRecord& record) const;
	bool ReadRecord(const QByteArray& id, CExternalLoginRecord& record, bool* isReadPtr) const;
	QByteArrayList SelectIds(const imtbase::IComplexCollectionFilter::FilterExpression& expression, bool* isReadPtr) const;

private:
	imtbase::IObjectCollection* m_collectionPtr = nullptr;

	mutable QMutex m_mutex;
	QMap<QByteArray, CExternalLoginRecord> m_records;
};


} // namespace imtauth


