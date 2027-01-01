// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtintegration/CExternalServiceConfiguration.h>


// ACF includes
#include <iser/CArchiveTag.h>
#include <iser/CPrimitiveTypesSerializer.h>
#include <istd/CChangeNotifier.h>


namespace imtintegration
{


namespace
{


template <typename Value>
bool SerializeValue(iser::IArchive& archive, const char* tagId, const char* description, Value& value)
{
	iser::CArchiveTag tag(tagId, description, iser::CArchiveTag::TT_LEAF);

	return archive.BeginTag(tag) && archive.Process(value) && archive.EndTag(tag);
}


bool SerializeEntry(iser::IArchive& archive, IExternalServiceConfiguration::Entry& entry)
{
	bool retVal = SerializeValue(archive, "ServiceId", "Service ID", entry.serviceId);
	retVal = retVal && SerializeValue(archive, "Name", "Name", entry.name);
	retVal = retVal && SerializeValue(archive, "CategoryId", "Category ID", entry.categoryId);
	retVal = retVal && SerializeValue(archive, "Custom", "Added by the tenant", entry.isCustom);
	retVal = retVal && SerializeValue(archive, "Enabled", "Is enabled", entry.isEnabled);
	retVal = retVal && SerializeValue(archive, "Default", "Default of its category", entry.isDefault);
	retVal = retVal && SerializeValue(archive, "WorkMode", "Work mode", entry.workMode);
	retVal = retVal && SerializeValue(archive, "Endpoint", "Endpoint", entry.endpoint);
	retVal = retVal && SerializeValue(archive, "Model", "Model", entry.model);
	retVal = retVal && SerializeValue(archive, "ProtectedApiKey", "Protected API key", entry.protectedApiKey);

	iser::CArchiveTag updatedAtTag("UpdatedAt", "Updated at", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(updatedAtTag);
	retVal = retVal && iser::CPrimitiveTypesSerializer::SerializeDateTime(archive, entry.updatedAt);
	retVal = retVal && archive.EndTag(updatedAtTag);

	return retVal;
}


} // anonymous namespace


// public methods of the structure IExternalServiceConfiguration::Entry

bool IExternalServiceConfiguration::Entry::operator==(const Entry& other) const
{
	return
				(serviceId == other.serviceId) &&
				(name == other.name) &&
				(categoryId == other.categoryId) &&
				(isCustom == other.isCustom) &&
				(isEnabled == other.isEnabled) &&
				(isDefault == other.isDefault) &&
				(workMode == other.workMode) &&
				(endpoint == other.endpoint) &&
				(model == other.model) &&
				(protectedApiKey == other.protectedApiKey) &&
				(updatedAt == other.updatedAt);
}


bool IExternalServiceConfiguration::Entry::operator!=(const Entry& other) const
{
	return !(*this == other);
}


// reimplemented (imtintegration::IExternalServiceConfiguration)

QByteArray CExternalServiceConfiguration::GetTenantId() const
{
	return m_tenantId;
}


void CExternalServiceConfiguration::SetTenantId(const QByteArray& tenantId)
{
	if (m_tenantId != tenantId){
		istd::CChangeNotifier notifier(this);

		m_tenantId = tenantId;
	}
}


IExternalServiceConfiguration::Entries CExternalServiceConfiguration::GetEntries() const
{
	return m_entries;
}


void CExternalServiceConfiguration::SetEntries(const Entries& entries)
{
	if (m_entries != entries){
		istd::CChangeNotifier notifier(this);

		m_entries = entries;
	}
}


// reimplemented (iser::ISerializable)

bool CExternalServiceConfiguration::Serialize(iser::IArchive& archive)
{
	istd::CChangeNotifier notifier(archive.IsStoring() ? nullptr : this);

	bool retVal = SerializeValue(archive, "TenantId", "Tenant ID", m_tenantId);

	iser::CArchiveTag servicesTag("Services", "Changed services", iser::CArchiveTag::TT_MULTIPLE);
	iser::CArchiveTag serviceTag("Service", "Settings of one service", iser::CArchiveTag::TT_GROUP, &servicesTag);

	int count = int(m_entries.size());
	retVal = retVal && archive.BeginMultiTag(servicesTag, serviceTag, count);

	if (!archive.IsStoring()){
		m_entries.clear();
	}

	for (int i = 0; retVal && (i < count); ++i){
		Entry entry = archive.IsStoring() ? m_entries.at(i) : Entry();

		retVal = retVal && archive.BeginTag(serviceTag);
		retVal = retVal && SerializeEntry(archive, entry);
		retVal = retVal && archive.EndTag(serviceTag);

		if (retVal && !archive.IsStoring()){
			m_entries.append(entry);
		}
	}

	retVal = retVal && archive.EndTag(servicesTag);

	return retVal;
}


// reimplemented (istd::IChangeable)

bool CExternalServiceConfiguration::CopyFrom(const IChangeable& object, CompatibilityMode /*mode*/)
{
	const CExternalServiceConfiguration* sourcePtr = dynamic_cast<const CExternalServiceConfiguration*>(&object);
	if (sourcePtr == nullptr){
		return false;
	}

	istd::CChangeNotifier notifier(this);

	m_tenantId = sourcePtr->m_tenantId;
	m_entries = sourcePtr->m_entries;

	return true;
}


bool CExternalServiceConfiguration::IsEqual(const IChangeable& object) const
{
	const CExternalServiceConfiguration* sourcePtr = dynamic_cast<const CExternalServiceConfiguration*>(&object);

	return (sourcePtr != nullptr) && (m_tenantId == sourcePtr->m_tenantId) && (m_entries == sourcePtr->m_entries);
}


istd::IChangeableUniquePtr CExternalServiceConfiguration::CloneMe(CompatibilityMode mode) const
{
	istd::IChangeableUniquePtr clonePtr(new CExternalServiceConfiguration);
	if (clonePtr->CopyFrom(*this, mode)){
		return clonePtr;
	}

	return istd::IChangeableUniquePtr();
}


bool CExternalServiceConfiguration::ResetData(CompatibilityMode /*mode*/)
{
	istd::CChangeNotifier notifier(this);

	m_tenantId.clear();
	m_entries.clear();

	return true;
}


} // namespace imtintegration


