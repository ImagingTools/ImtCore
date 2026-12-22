// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CContractDocumentFilter.h>


// ACF includes
#include <istd/CChangeNotifier.h>
#include <iser/IArchive.h>
#include <iser/CArchiveTag.h>
#include <iser/CPrimitiveTypesSerializer.h>


namespace imtauth
{


// public methods

CContractDocumentFilter::CContractDocumentFilter()
	:m_filterMode(FM_ANY)
{
}


// reimplemented (imtauth::IContractDocumentFilter)

IContractDocumentFilter::FilterMode CContractDocumentFilter::GetFilterMode() const
{
	return m_filterMode;
}


void CContractDocumentFilter::SetFilterMode(FilterMode mode)
{
	if (m_filterMode != mode){
		istd::CChangeNotifier notifier(this);

		m_filterMode = mode;
	}
}


QByteArrayList CContractDocumentFilter::GetContractIds() const
{
	return m_contractIds;
}


void CContractDocumentFilter::SetContractIds(const QByteArrayList& contractIds)
{
	if (m_contractIds != contractIds){
		istd::CChangeNotifier notifier(this);

		m_contractIds = contractIds;
	}
}


// reimplemented (iser::ISerializable)

bool CContractDocumentFilter::Serialize(iser::IArchive& archive)
{
	istd::CChangeNotifier notifier(archive.IsStoring() ? nullptr : this, &istd::IChangeable::GetAllChanges());

	iser::CArchiveTag filterModeTag("FilterMode", "Filter mode", iser::CArchiveTag::TT_LEAF);
	bool retVal = archive.BeginTag(filterModeTag);
	retVal = retVal && I_SERIALIZE_ENUM(FilterMode, archive, m_filterMode);
	retVal = retVal && archive.EndTag(filterModeTag);

	retVal = retVal && iser::CPrimitiveTypesSerializer::SerializeContainer<QByteArrayList>(archive, m_contractIds, "ContractIds", "ContractId");

	return retVal;
}


// reimplemented (istd::IChangeable)

int CContractDocumentFilter::GetSupportedOperations() const
{
	return SO_CLONE | SO_COPY | SO_RESET;
}


bool CContractDocumentFilter::CopyFrom(const IChangeable& object, CompatibilityMode /*mode*/)
{
	const IContractDocumentFilter* sourcePtr = dynamic_cast<const IContractDocumentFilter*>(&object);
	if (sourcePtr == nullptr){
		return false;
	}

	istd::CChangeNotifier notifier(this, &istd::IChangeable::GetAllChanges());

	m_filterMode = sourcePtr->GetFilterMode();
	m_contractIds = sourcePtr->GetContractIds();

	return true;
}


istd::IChangeableUniquePtr CContractDocumentFilter::CloneMe(CompatibilityMode mode) const
{
	istd::IChangeableUniquePtr clonePtr(new CContractDocumentFilter());
	if (clonePtr->CopyFrom(*this, mode)){
		return clonePtr;
	}

	return nullptr;
}


bool CContractDocumentFilter::ResetData(CompatibilityMode /*mode*/)
{
	istd::CChangeNotifier notifier(this, &istd::IChangeable::GetAllChanges());

	m_filterMode = FM_ANY;
	m_contractIds.clear();

	return true;
}


} // namespace imtauth


