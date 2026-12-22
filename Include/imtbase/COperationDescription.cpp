// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtbase/COperationDescription.h>


// ImtCore includes
#include <imtcore/Version.h>

// ACF includes
#include <istd/TDelPtr.h>
#include <istd/CChangeNotifier.h>
#include <iser/IArchive.h>
#include <iser/CArchiveTag.h>
#include <iser/CPrimitiveTypesSerializer.h>


namespace imtbase
{


// public methods

COperationDescription::COperationDescription()
{
}


void COperationDescription::SetOperationTypeId(const QByteArray& operationTypeId)
{
	if (m_operationTypeId != operationTypeId){
		istd::CChangeNotifier changeNotifier(this);

		m_operationTypeId = operationTypeId;
	}
}


void COperationDescription::SetKey(const QByteArray& key)
{
	if (m_key != key){
		istd::CChangeNotifier changeNotifier(this);

		m_key = key;
	}
}


void COperationDescription::SetKeyName(const QString& keyName)
{
	if (m_keyName != keyName){
		istd::CChangeNotifier changeNotifier(this);

		m_keyName = keyName;
	}
}


void COperationDescription::SetOldValue(const QByteArray& oldValue)
{
	if (m_oldValue != oldValue){
		istd::CChangeNotifier changeNotifier(this);

		m_oldValue = oldValue;
	}
}


void COperationDescription::SetNewValue(const QByteArray& newValue)
{
	if (m_newValue != newValue){
		istd::CChangeNotifier changeNotifier(this);

		m_newValue = newValue;
	}
}


// reimplemented (imtbase::IOperationDescription)

QByteArray COperationDescription::GetOperationTypeId() const
{
	return m_operationTypeId;
}


QByteArray COperationDescription::GetKey() const
{
	return m_key;
}


QString COperationDescription::GetKeyName() const
{
	return m_keyName;
}


QByteArray COperationDescription::GetOldValue() const
{
	return m_oldValue;
}


QByteArray COperationDescription::GetNewValue() const
{
	return m_newValue;
}


// reimplemented (iser::ISerializable)

bool COperationDescription::Serialize(iser::IArchive& archive)
{
	istd::CChangeNotifier notifier(archive.IsStoring() ? nullptr : this);

	bool retVal = true;

	iser::CArchiveTag operationTypeTag("OperationTypeId", "Operation type ID", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(operationTypeTag);
	retVal = retVal && archive.Process(m_operationTypeId);
	retVal = retVal && archive.EndTag(operationTypeTag);

	iser::CArchiveTag keyTag("Key", "Key of the field being modified", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(keyTag);
	retVal = retVal && archive.Process(m_key);
	retVal = retVal && archive.EndTag(keyTag);

	iser::CArchiveTag keyNameTag("KeyName", "Key name of the field being modified", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(keyNameTag);
	retVal = retVal && archive.Process(m_keyName);
	retVal = retVal && archive.EndTag(keyNameTag);

	iser::CArchiveTag oldValueTag("OldValue", "Old value", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(oldValueTag);
	retVal = retVal && archive.Process(m_oldValue);
	retVal = retVal && archive.EndTag(oldValueTag);

	iser::CArchiveTag newValueTag("NewValue", "New value", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(newValueTag);
	retVal = retVal && archive.Process(m_newValue);
	retVal = retVal && archive.EndTag(newValueTag);

	return retVal;
}


// reimplemented (istd::IChangeable)

int COperationDescription::GetSupportedOperations() const
{
	return SO_CLONE | SO_COPY | SO_RESET;
}


bool COperationDescription::CopyFrom(const IChangeable& object, CompatibilityMode /*mode*/)
{
	// Any implementation of the interface can be copied: all of its data is accessible through it.
	const IOperationDescription* sourcePtr = dynamic_cast<const IOperationDescription*>(&object);
	if (sourcePtr != nullptr){
		istd::CChangeNotifier changeNotifier(this);

		m_operationTypeId = sourcePtr->GetOperationTypeId();
		m_key = sourcePtr->GetKey();
		m_keyName = sourcePtr->GetKeyName();
		m_oldValue = sourcePtr->GetOldValue();
		m_newValue = sourcePtr->GetNewValue();

		return true;
	}

	return false;
}


istd::IChangeableUniquePtr COperationDescription::CloneMe(CompatibilityMode mode) const
{
	istd::IChangeableUniquePtr clonePtr(new COperationDescription);
	if (clonePtr->CopyFrom(*this, mode)){
		return clonePtr;
	}

	return nullptr;
}


bool COperationDescription::ResetData(CompatibilityMode /*mode*/)
{
	istd::CChangeNotifier changeNotifier(this);

	m_operationTypeId.clear();
	m_key.clear();
	m_keyName.clear();
	m_oldValue.clear();
	m_newValue.clear();

	return true;
}


} // namespace imtbase


