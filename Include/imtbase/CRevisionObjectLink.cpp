// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtbase/CRevisionObjectLink.h>


// STL includes
#include <limits>

// ACF includes
#include <istd/CChangeNotifier.h>
#include <iser/IArchive.h>
#include <iser/CArchiveTag.h>

// ImtCore includes
#include <imtbase/IRevisionController.h>


namespace imtbase
{


// public methods

CRevisionObjectLink::CRevisionObjectLink()
	:m_collectionPtr(nullptr),
	m_revision(0)
{
}


void CRevisionObjectLink::SetCollectionPtr(const imtbase::IObjectCollection* collectionPtr)
{
	m_collectionPtr = collectionPtr;
}


void CRevisionObjectLink::SetRevision(qlonglong revision)
{
	if (m_revision != revision){
		istd::CChangeNotifier changeNotifier(this);

		m_revision = revision;
	}
}


void CRevisionObjectLink::SetValuePath(const QByteArrayList& valuePath)
{
	if (m_valuePath != valuePath){
		istd::CChangeNotifier changeNotifier(this);

		m_valuePath = valuePath;
	}
}


void CRevisionObjectLink::SetLinkedTypeId(const QByteArray& linkedTypeId)
{
	if (m_linkedTypeId != linkedTypeId){
		istd::CChangeNotifier changeNotifier(this);

		m_linkedTypeId = linkedTypeId;
	}
}


// reimplemented (imtbase::IRevisionObjectLink)

qlonglong CRevisionObjectLink::GetRevision() const
{
	return m_revision;
}


QByteArrayList CRevisionObjectLink::GetValuePath() const
{
	return m_valuePath;
}


QByteArray CRevisionObjectLink::GetLinkedTypeId() const
{
	return m_linkedTypeId;
}


bool CRevisionObjectLink::GetRevisionObject(imtbase::IObjectCollection::DataPtr& objectPtr) const
{
	objectPtr.Reset();

	if ((m_collectionPtr == nullptr) || m_objectUuid.isEmpty()){
		return false;
	}

	// The revision controller takes the revision as int.
	if ((m_revision < 0) || (m_revision > std::numeric_limits<int>::max())){
		return false;
	}

	const IRevisionController* revisionControllerPtr = m_collectionPtr->GetRevisionController();
	if (revisionControllerPtr == nullptr){
		return false;
	}

	idoc::MetaInfoPtr metaInfoPtr;

	return revisionControllerPtr->GetRevisionData(*m_collectionPtr, m_objectUuid, int(m_revision), objectPtr, metaInfoPtr) && objectPtr.IsValid();
}


// reimplemented (imtbase::ICollectionObjectLink)

const imtbase::IObjectCollection* CRevisionObjectLink::GetCollection() const
{
	return m_collectionPtr;
}


// reimplemented (imtbase::IIdentifiable)

QByteArray CRevisionObjectLink::GetObjectUuid() const
{
	return m_objectUuid;
}


bool CRevisionObjectLink::SetObjectUuid(const QByteArray& objectUuid)
{
	if (m_objectUuid != objectUuid){
		istd::CChangeNotifier changeNotifier(this);

		m_objectUuid = objectUuid;
	}

	return true;
}


// reimplemented (iser::IObject)

QByteArray CRevisionObjectLink::GetFactoryId() const
{
	return GetTypeName();
}


// reimplemented (iser::ISerializable)

bool CRevisionObjectLink::Serialize(iser::IArchive& archive)
{
	static const iser::CArchiveTag objectUuidTag("ObjectUuid", "ID of the linked object", iser::CArchiveTag::TT_LEAF);
	static const iser::CArchiveTag revisionTag("Revision", "Revision of the linked object", iser::CArchiveTag::TT_LEAF);
	static const iser::CArchiveTag linkedTypeIdTag("LinkedTypeId", "Factory ID of the linked value", iser::CArchiveTag::TT_LEAF);
	static const iser::CArchiveTag valuePathTag("ValuePath", "Path of the value in the linked object", iser::CArchiveTag::TT_MULTIPLE);
	static const iser::CArchiveTag keyTag("Key", "Key of a part", iser::CArchiveTag::TT_LEAF, &valuePathTag);

	QByteArray objectUuid = m_objectUuid;
	qint64 revision = m_revision;
	QByteArray linkedTypeId = m_linkedTypeId;
	QByteArrayList valuePath;
	if (archive.IsStoring()){
		valuePath = m_valuePath;
	}

	bool retVal = true;
	retVal = retVal && archive.TagAndProcess(objectUuidTag, objectUuid);
	retVal = retVal && archive.TagAndProcess(revisionTag, revision);
	retVal = retVal && archive.TagAndProcess(linkedTypeIdTag, linkedTypeId);

	int keysCount = int(valuePath.size());
	retVal = retVal && archive.BeginMultiTag(valuePathTag, keyTag, keysCount);

	for (int i = 0; retVal && (i < keysCount); ++i){
		if (!archive.IsStoring()){
			valuePath.push_back(QByteArray());
		}

		retVal = retVal && archive.TagAndProcess(keyTag, valuePath[i]);
	}

	retVal = retVal && archive.EndTag(valuePathTag);

	if (retVal && !archive.IsStoring()){
		istd::CChangeNotifier changeNotifier(this);

		m_objectUuid = objectUuid;
		m_revision = revision;
		m_linkedTypeId = linkedTypeId;
		m_valuePath = valuePath;
	}

	return retVal;
}


// reimplemented (istd::IChangeable)

int CRevisionObjectLink::GetSupportedOperations() const
{
	return SO_CLONE | SO_COMPARE | SO_COPY | SO_RESET;
}


bool CRevisionObjectLink::CopyFrom(const IChangeable& object, CompatibilityMode /*mode*/)
{
	const IRevisionObjectLink* sourcePtr = dynamic_cast<const IRevisionObjectLink*>(&object);
	if (sourcePtr == nullptr){
		return false;
	}

	istd::CChangeNotifier changeNotifier(this);

	m_collectionPtr = sourcePtr->GetCollection();
	m_objectUuid = sourcePtr->GetObjectUuid();
	m_revision = sourcePtr->GetRevision();
	m_valuePath = sourcePtr->GetValuePath();
	m_linkedTypeId = sourcePtr->GetLinkedTypeId();

	return true;
}


bool CRevisionObjectLink::IsEqual(const IChangeable& object) const
{
	const IRevisionObjectLink* sourcePtr = dynamic_cast<const IRevisionObjectLink*>(&object);
	if (sourcePtr == nullptr){
		return false;
	}

	return
				(m_collectionPtr == sourcePtr->GetCollection()) &&
				(m_objectUuid == sourcePtr->GetObjectUuid()) &&
				(m_revision == sourcePtr->GetRevision()) &&
				(m_valuePath == sourcePtr->GetValuePath()) &&
				(m_linkedTypeId == sourcePtr->GetLinkedTypeId());
}


istd::IChangeableUniquePtr CRevisionObjectLink::CloneMe(CompatibilityMode mode) const
{
	istd::IChangeableUniquePtr clonePtr(new CRevisionObjectLink);
	if (clonePtr->CopyFrom(*this, mode)){
		return clonePtr;
	}

	return nullptr;
}


bool CRevisionObjectLink::ResetData(CompatibilityMode /*mode*/)
{
	istd::CChangeNotifier changeNotifier(this);

	m_objectUuid.clear();
	m_revision = 0;
	m_valuePath.clear();
	m_linkedTypeId.clear();

	return true;
}


// static methods

QByteArray CRevisionObjectLink::GetTypeName()
{
	return QByteArrayLiteral("RevisionObjectLink");
}


} // namespace imtbase


