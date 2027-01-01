// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtbase/CObjectChange.h>


// STL includes
#include <limits>

// ACF includes
#include <istd/CChangeNotifier.h>
#include <iser/IArchive.h>
#include <iser/CArchiveTag.h>
#include <iser/CMemoryReadArchive.h>
#include <iser/CMemoryWriteArchive.h>

// ImtCore includes
#include <imtbase/CCompositeDifference.h>
#include <imtbase/CUnknownObject.h>
#include <imtbase/CUnknownObjectDifference.h>


namespace imtbase
{


namespace
{


/**
	Object as it is stored in the archive. An empty type ID means that there is no object.
*/
struct StoredObject
{
	QByteArray typeId;
	QByteArray data;
};


bool PackObject(const iser::IObject* objectPtr, const iser::IVersionInfo& versionInfo, StoredObject& result)
{
	if (objectPtr == nullptr){
		return true;
	}

	result.typeId = objectPtr->GetFactoryId();
	if (result.typeId.isEmpty()){
		return false;
	}

	const CUnknownObject* unknownObjectPtr = dynamic_cast<const CUnknownObject*>(objectPtr);
	if (unknownObjectPtr != nullptr){
		result.data = unknownObjectPtr->GetStoredData();

		return true;
	}

	iser::CMemoryWriteArchive objectArchive(&versionInfo);

	// The object is only read when it is stored.
	if (!const_cast<iser::IObject*>(objectPtr)->Serialize(objectArchive)){
		return false;
	}

	result.data = QByteArray(static_cast<const char*>(objectArchive.GetBuffer()), objectArchive.GetBufferSize());

	return true;
}


/**
	Create the stored object again.
	\return The object, or an invalid pointer if its type is not known or its data cannot be read.
*/
iser::IObjectUniquePtr UnpackObject(const StoredObject& storedObject, const iser::IObjectFactory* factoryPtr)
{
	if (factoryPtr == nullptr){
		return iser::IObjectUniquePtr();
	}

	iser::IObjectUniquePtr objectPtr = factoryPtr->CreateInstance(storedObject.typeId);
	if (!objectPtr.IsValid()){
		return iser::IObjectUniquePtr();
	}

	CCompositeDifference* compositeDifferencePtr = objectPtr.GetPtr<CCompositeDifference>();
	if (compositeDifferencePtr != nullptr){
		compositeDifferencePtr->SetObjectFactory(factoryPtr);
	}

	iser::CMemoryReadArchive objectArchive(storedObject.data.constData(), int(storedObject.data.size()));
	if (!objectArchive.IsValid() || !objectPtr->Serialize(objectArchive)){
		return iser::IObjectUniquePtr();
	}

	return objectPtr;
}


iser::IObjectUniquePtr UnpackValue(const StoredObject& storedObject, const iser::IObjectFactory* factoryPtr)
{
	if (storedObject.typeId.isEmpty()){
		return iser::IObjectUniquePtr();
	}

	iser::IObjectUniquePtr valuePtr = UnpackObject(storedObject, factoryPtr);
	if (!valuePtr.IsValid()){
		valuePtr = iser::IObjectUniquePtr(new CUnknownObject(storedObject.typeId, storedObject.data));
	}

	return valuePtr;
}


IObjectDifferenceUniquePtr UnpackDifference(const StoredObject& storedObject, const iser::IObjectFactory* factoryPtr)
{
	if (storedObject.typeId.isEmpty()){
		return IObjectDifferenceUniquePtr();
	}

	IObjectDifferenceUniquePtr differencePtr;
	if (!differencePtr.MoveCastedPtr(UnpackObject(storedObject, factoryPtr))){
		differencePtr = IObjectDifferenceUniquePtr(new CUnknownObjectDifference(storedObject.typeId, storedObject.data));
	}

	return differencePtr;
}


bool SerializeStoredObject(iser::IArchive& archive, const iser::CArchiveTag& objectTag, StoredObject& storedObject)
{
	static const iser::CArchiveTag typeIdTag("TypeId", "Factory ID of the object, empty if there is no object", iser::CArchiveTag::TT_LEAF);
	static const iser::CArchiveTag dataSizeTag("DataSize", "Size of the object data in bytes", iser::CArchiveTag::TT_LEAF);
	static const iser::CArchiveTag dataTag("Data", "Object data", iser::CArchiveTag::TT_LEAF);

	bool retVal = archive.BeginTag(objectTag);

	retVal = retVal && archive.TagAndProcess(typeIdTag, storedObject.typeId);

	if (retVal && !storedObject.typeId.isEmpty()){
		if (storedObject.data.size() > std::numeric_limits<qint32>::max()){
			return false;
		}

		qint32 dataSize = qint32(storedObject.data.size());
		retVal = retVal && archive.TagAndProcess(dataSizeTag, dataSize);
		if (!retVal || (dataSize < 0)){
			return false;
		}

		if (dataSize > 0){
			if (!archive.IsStoring()){
				storedObject.data.resize(dataSize);
			}

			// A data block is written as it is to a binary archive and Base64 encoded to a text archive, so nested
			// differences are encoded only once.
			retVal = retVal && archive.BeginTag(dataTag);
			retVal = retVal && archive.ProcessData(storedObject.data.data(), dataSize);
			retVal = retVal && archive.EndTag(dataTag);
		}
	}

	retVal = retVal && archive.EndTag(objectTag);

	return retVal;
}


/**
	Copy a part of a change that is accessible through the interface only.
*/
template <class ObjectInterface>
bool CloneObject(const ObjectInterface* sourcePtr, istd::TSharedInterfacePtr<ObjectInterface>& result)
{
	if (sourcePtr == nullptr){
		result.Reset();

		return true;
	}

	istd::IChangeableUniquePtr clonePtr = sourcePtr->CloneMe();

	return clonePtr.IsValid() && result.MoveCastedPtr(std::move(clonePtr));
}


} // namespace


// public methods

CObjectChange::CObjectChange(const iser::IObjectFactory* factoryPtr)
	:m_factoryPtr(factoryPtr)
{
}


void CObjectChange::SetObjectFactory(const iser::IObjectFactory* factoryPtr)
{
	m_factoryPtr = factoryPtr;
}


void CObjectChange::SetChangeTypeId(const QByteArray& changeTypeId)
{
	if (m_changeTypeId != changeTypeId){
		istd::CChangeNotifier changeNotifier(this);

		m_changeTypeId = changeTypeId;
	}
}


void CObjectChange::SetKey(const QByteArray& key)
{
	if (m_key != key){
		istd::CChangeNotifier changeNotifier(this);

		m_key = key;
	}
}


void CObjectChange::SetKeyName(const QString& keyName)
{
	if (m_keyName != keyName){
		istd::CChangeNotifier changeNotifier(this);

		m_keyName = keyName;
	}
}


void CObjectChange::SetOldValue(iser::IObjectUniquePtr valuePtr)
{
	istd::CChangeNotifier changeNotifier(this);

	m_oldValuePtr.FromUnique(std::move(valuePtr));
}


void CObjectChange::SetNewValue(iser::IObjectUniquePtr valuePtr)
{
	istd::CChangeNotifier changeNotifier(this);

	m_newValuePtr.FromUnique(std::move(valuePtr));
}


void CObjectChange::SetDifference(IObjectDifferenceUniquePtr differencePtr)
{
	istd::CChangeNotifier changeNotifier(this);

	m_differencePtr.FromUnique(std::move(differencePtr));
}


// reimplemented (imtbase::IObjectChange)

QByteArray CObjectChange::GetChangeTypeId() const
{
	return m_changeTypeId;
}


QByteArray CObjectChange::GetKey() const
{
	return m_key;
}


QString CObjectChange::GetKeyName() const
{
	return m_keyName;
}


const iser::IObject* CObjectChange::GetOldValue() const
{
	return m_oldValuePtr.GetPtr();
}


const iser::IObject* CObjectChange::GetNewValue() const
{
	return m_newValuePtr.GetPtr();
}


const IObjectDifference* CObjectChange::GetDifference() const
{
	return m_differencePtr.GetPtr();
}


// reimplemented (iser::IObject)

QByteArray CObjectChange::GetFactoryId() const
{
	return GetTypeName();
}


// reimplemented (iser::ISerializable)

bool CObjectChange::Serialize(iser::IArchive& archive)
{
	static const iser::CArchiveTag changeTypeIdTag("ChangeTypeId", "Type of the change", iser::CArchiveTag::TT_LEAF);
	static const iser::CArchiveTag keyTag("Key", "Key of the changed part", iser::CArchiveTag::TT_LEAF);
	static const iser::CArchiveTag keyNameTag("KeyName", "Name of the changed part", iser::CArchiveTag::TT_LEAF);
	static const iser::CArchiveTag oldValueTag("OldValue", "Value before the change", iser::CArchiveTag::TT_GROUP);
	static const iser::CArchiveTag newValueTag("NewValue", "Value after the change", iser::CArchiveTag::TT_GROUP);
	static const iser::CArchiveTag differenceTag("Difference", "Difference between the values", iser::CArchiveTag::TT_GROUP);

	StoredObject oldValue;
	StoredObject newValue;
	StoredObject difference;

	if (archive.IsStoring()){
		const iser::IVersionInfo& versionInfo = archive.GetVersionInfo();

		if (		!PackObject(m_oldValuePtr.GetPtr(), versionInfo, oldValue) ||
					!PackObject(m_newValuePtr.GetPtr(), versionInfo, newValue) ||
					!PackObject(m_differencePtr.GetPtr(), versionInfo, difference)){
			return false;
		}
	}

	QByteArray changeTypeId = m_changeTypeId;
	QByteArray key = m_key;
	QString keyName = m_keyName;

	bool retVal = true;
	retVal = retVal && archive.TagAndProcess(changeTypeIdTag, changeTypeId);
	retVal = retVal && archive.TagAndProcess(keyTag, key);
	retVal = retVal && archive.TagAndProcess(keyNameTag, keyName);
	retVal = retVal && SerializeStoredObject(archive, oldValueTag, oldValue);
	retVal = retVal && SerializeStoredObject(archive, newValueTag, newValue);
	retVal = retVal && SerializeStoredObject(archive, differenceTag, difference);

	if (retVal && !archive.IsStoring()){
		istd::CChangeNotifier changeNotifier(this);

		m_changeTypeId = changeTypeId;
		m_key = key;
		m_keyName = keyName;
		m_oldValuePtr.FromUnique(UnpackValue(oldValue, m_factoryPtr));
		m_newValuePtr.FromUnique(UnpackValue(newValue, m_factoryPtr));
		m_differencePtr.FromUnique(UnpackDifference(difference, m_factoryPtr));
	}

	return retVal;
}


// reimplemented (istd::IChangeable)

int CObjectChange::GetSupportedOperations() const
{
	return SO_CLONE | SO_COPY | SO_RESET;
}


bool CObjectChange::CopyFrom(const IChangeable& object, CompatibilityMode /*mode*/)
{
	const IObjectChange* sourcePtr = dynamic_cast<const IObjectChange*>(&object);
	if (sourcePtr == nullptr){
		return false;
	}

	iser::IObjectSharedPtr oldValuePtr;
	iser::IObjectSharedPtr newValuePtr;
	DifferencePtr differencePtr;

	const CObjectChange* sourceImplPtr = dynamic_cast<const CObjectChange*>(&object);
	if (sourceImplPtr != nullptr){
		// The values are not changed any more after they were set, so both entries can share them.
		oldValuePtr = sourceImplPtr->m_oldValuePtr;
		newValuePtr = sourceImplPtr->m_newValuePtr;
		differencePtr = sourceImplPtr->m_differencePtr;
	}
	else if (	!CloneObject(sourcePtr->GetOldValue(), oldValuePtr) ||
				!CloneObject(sourcePtr->GetNewValue(), newValuePtr) ||
				!CloneObject(sourcePtr->GetDifference(), differencePtr)){
		return false;
	}

	istd::CChangeNotifier changeNotifier(this);

	m_changeTypeId = sourcePtr->GetChangeTypeId();
	m_key = sourcePtr->GetKey();
	m_keyName = sourcePtr->GetKeyName();
	m_oldValuePtr = oldValuePtr;
	m_newValuePtr = newValuePtr;
	m_differencePtr = differencePtr;

	return true;
}


istd::IChangeableUniquePtr CObjectChange::CloneMe(CompatibilityMode mode) const
{
	istd::IChangeableUniquePtr clonePtr(new CObjectChange(m_factoryPtr));
	if (clonePtr->CopyFrom(*this, mode)){
		return clonePtr;
	}

	return nullptr;
}


bool CObjectChange::ResetData(CompatibilityMode /*mode*/)
{
	istd::CChangeNotifier changeNotifier(this);

	m_changeTypeId.clear();
	m_key.clear();
	m_keyName.clear();
	m_oldValuePtr.Reset();
	m_newValuePtr.Reset();
	m_differencePtr.Reset();

	return true;
}


// static methods

QByteArray CObjectChange::GetTypeName()
{
	return QByteArrayLiteral("ObjectChange");
}


} // namespace imtbase


