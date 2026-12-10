// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtcol/CObjectIdFilter.h>


// ACF includes
#include <istd/CChangeNotifier.h>
#include <iser/IArchive.h>
#include <iser/CArchiveTag.h>
#include <iser/CPrimitiveTypesSerializer.h>


namespace imtcol
{


// public methods

// reimplemented (imtcol::IObjectIdFilter)

QByteArrayList CObjectIdFilter::GetObjectIds() const
{
	return m_objectIds;
}


void CObjectIdFilter::SetObjectIds(const QByteArrayList& objectIds)
{
	if (m_objectIds != objectIds){
		istd::CChangeNotifier notifier(this);

		m_objectIds = objectIds;
	}
}


IObjectIdFilter::ConditionType CObjectIdFilter::GetConditionType() const
{
	return m_conditionType;
}


void CObjectIdFilter::SetConditionType(ConditionType type)
{
	if (m_conditionType != type){
		istd::CChangeNotifier notifier(this);

		m_conditionType = type;
	}
}


// reimplemented (iser::ISerializable)

bool CObjectIdFilter::Serialize(iser::IArchive& archive)
{
	istd::CChangeNotifier notifier(archive.IsStoring() ? nullptr : this, &istd::IChangeable::GetAllChanges());

	bool retVal = iser::CPrimitiveTypesSerializer::SerializeContainer<QByteArrayList>(archive, m_objectIds, "ObjectIds", "ObjectId");

	iser::CArchiveTag conditionTypeTag("ConditionType", "Condition Type", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(conditionTypeTag);
	retVal = retVal && I_SERIALIZE_ENUM(ConditionType, archive, m_conditionType);
	retVal = retVal && archive.EndTag(conditionTypeTag);

	return retVal;
}


// reimplemented (istd::IChangeable)

int CObjectIdFilter::GetSupportedOperations() const
{
	return SO_CLONE | SO_COPY | SO_COMPARE | SO_RESET;
}


bool CObjectIdFilter::CopyFrom(const IChangeable& object, CompatibilityMode /*mode*/)
{
	const auto sourcePtr = dynamic_cast<const IObjectIdFilter*>(&object);
	if (sourcePtr == nullptr){
		return false;
	}

	istd::CChangeNotifier notifier(this, &istd::IChangeable::GetAllChanges());

	m_objectIds = sourcePtr->GetObjectIds();
	m_conditionType = sourcePtr->GetConditionType();

	return true;
}


bool CObjectIdFilter::IsEqual(const IChangeable& object) const
{
	const auto otherPtr = dynamic_cast<const IObjectIdFilter*>(&object);
	if (otherPtr == nullptr){
		return false;
	}

	return (m_objectIds == otherPtr->GetObjectIds()) && (m_conditionType == otherPtr->GetConditionType());
}


istd::IChangeableUniquePtr CObjectIdFilter::CloneMe(CompatibilityMode mode) const
{
	istd::IChangeableUniquePtr clonePtr(new CObjectIdFilter());
	if (!clonePtr->CopyFrom(*this, mode)){
		return nullptr;
	}

	return clonePtr;
}


bool CObjectIdFilter::ResetData(CompatibilityMode /*mode*/)
{
	istd::CChangeNotifier notifier(this, &istd::IChangeable::GetAllChanges());

	m_objectIds.clear();
	m_conditionType = CT_IN;

	return true;
}


} // namespace imtcol

