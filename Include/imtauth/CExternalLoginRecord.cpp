// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CExternalLoginRecord.h>


// ACF includes
#include <istd/CChangeNotifier.h>
#include <iser/IArchive.h>
#include <iser/CArchiveTag.h>
#include <iser/CPrimitiveTypesSerializer.h>


namespace imtauth
{


// public methods

QByteArray CExternalLoginRecord::GetId() const
{
	return m_id;
}


void CExternalLoginRecord::SetId(const QByteArray& id)
{
	if (m_id != id){
		istd::CChangeNotifier changeNotifier(this);
		m_id = id;
	}
}


QByteArray CExternalLoginRecord::GetKind() const
{
	return m_kind;
}


void CExternalLoginRecord::SetKind(const QByteArray& kind)
{
	if (m_kind != kind){
		istd::CChangeNotifier changeNotifier(this);
		m_kind = kind;
	}
}


QByteArray CExternalLoginRecord::GetLookupKey() const
{
	return m_lookupKey;
}


void CExternalLoginRecord::SetLookupKey(const QByteArray& lookupKey)
{
	if (m_lookupKey != lookupKey){
		istd::CChangeNotifier changeNotifier(this);
		m_lookupKey = lookupKey;
	}
}


QDateTime CExternalLoginRecord::GetExpiresAt() const
{
	return m_expiresAt;
}


void CExternalLoginRecord::SetExpiresAt(const QDateTime& expiresAt)
{
	if (m_expiresAt != expiresAt){
		istd::CChangeNotifier changeNotifier(this);
		m_expiresAt = expiresAt;
	}
}


QByteArray CExternalLoginRecord::GetData() const
{
	return m_data;
}


void CExternalLoginRecord::SetData(const QByteArray& data)
{
	if (m_data != data){
		istd::CChangeNotifier changeNotifier(this);
		m_data = data;
	}
}


// reimplemented (iser::ISerializable)

bool CExternalLoginRecord::Serialize(iser::IArchive& archive)
{
	istd::CChangeNotifier changeNotifier(archive.IsStoring() ? nullptr : this);

	bool retVal = true;

	static iser::CArchiveTag idTag("Id", "Record identifier");
	retVal = retVal && archive.BeginTag(idTag);
	retVal = retVal && archive.Process(m_id);
	retVal = retVal && archive.EndTag(idTag);

	static iser::CArchiveTag kindTag("Kind", "Kind of the record");
	retVal = retVal && archive.BeginTag(kindTag);
	retVal = retVal && archive.Process(m_kind);
	retVal = retVal && archive.EndTag(kindTag);

	static iser::CArchiveTag lookupKeyTag("LookupKey", "Key the record is found by");
	retVal = retVal && archive.BeginTag(lookupKeyTag);
	retVal = retVal && archive.Process(m_lookupKey);
	retVal = retVal && archive.EndTag(lookupKeyTag);

	static iser::CArchiveTag expiresAtTag("ExpiresAt", "Expiration time");
	retVal = retVal && archive.BeginTag(expiresAtTag);
	retVal = retVal && iser::CPrimitiveTypesSerializer::SerializeDateTime(archive, m_expiresAt);
	retVal = retVal && archive.EndTag(expiresAtTag);

	static iser::CArchiveTag dataTag("Data", "Data of the record (JSON)");
	retVal = retVal && archive.BeginTag(dataTag);
	retVal = retVal && archive.Process(m_data);
	retVal = retVal && archive.EndTag(dataTag);

	return retVal;
}


// reimplemented (istd::IChangeable)

bool CExternalLoginRecord::CopyFrom(const IChangeable& object, CompatibilityMode /*mode*/)
{
	const CExternalLoginRecord* sourcePtr = dynamic_cast<const CExternalLoginRecord*>(&object);
	if (sourcePtr == nullptr){
		return false;
	}

	istd::CChangeNotifier changeNotifier(this);

	m_id = sourcePtr->m_id;
	m_kind = sourcePtr->m_kind;
	m_lookupKey = sourcePtr->m_lookupKey;
	m_expiresAt = sourcePtr->m_expiresAt;
	m_data = sourcePtr->m_data;

	return true;
}


bool CExternalLoginRecord::IsEqual(const IChangeable& object) const
{
	const CExternalLoginRecord* sourcePtr = dynamic_cast<const CExternalLoginRecord*>(&object);
	if (sourcePtr == nullptr){
		return false;
	}

	return
				m_id == sourcePtr->m_id &&
				m_kind == sourcePtr->m_kind &&
				m_lookupKey == sourcePtr->m_lookupKey &&
				m_expiresAt == sourcePtr->m_expiresAt &&
				m_data == sourcePtr->m_data;
}


istd::IChangeableUniquePtr CExternalLoginRecord::CloneMe(CompatibilityMode mode) const
{
	istd::IChangeableUniquePtr clonePtr(new CExternalLoginRecord);
	if (clonePtr->CopyFrom(*this, mode)){
		return clonePtr;
	}

	return istd::IChangeableUniquePtr();
}


bool CExternalLoginRecord::ResetData(CompatibilityMode /*mode*/)
{
	istd::CChangeNotifier changeNotifier(this);

	m_id.clear();
	m_kind.clear();
	m_lookupKey.clear();
	m_expiresAt = QDateTime();
	m_data.clear();

	return true;
}


} // namespace imtauth


