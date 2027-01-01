// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtintegrationdb/CExternalServiceConfigurationDbDelegateComp.h>


namespace imtintegrationdb
{


// protected methods

// reimplemented (imtauthdb::CSerializedObjectDbDelegateCompBase)

istd::IChangeableUniquePtr CExternalServiceConfigurationDbDelegateComp::CreateDataObject() const
{
	istd::TUniqueInterfacePtr<imtintegration::IExternalServiceConfiguration> objectPtr = m_dataFactoryCompPtr.CreateInstance();

	return objectPtr;
}


bool CExternalServiceConfigurationDbDelegateComp::GetColumns(const istd::IChangeable& object, Columns& columns) const
{
	const imtintegration::IExternalServiceConfiguration* configurationPtr = dynamic_cast<const imtintegration::IExternalServiceConfiguration*>(&object);
	if (configurationPtr == nullptr){
		return false;
	}

	columns.append({QStringLiteral("TenantId"), IdLiteral(configurationPtr->GetTenantId())});

	return true;
}


} // namespace imtintegrationdb


