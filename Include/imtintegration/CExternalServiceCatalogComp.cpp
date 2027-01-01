// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtintegration/CExternalServiceCatalogComp.h>


namespace imtintegration
{


// reimplemented (imtintegration::IExternalServiceCatalog)

IExternalServiceCatalog::Categories CExternalServiceCatalogComp::GetCategories() const
{
	Categories retVal;

	const int count = qMin(m_categoryIdsAttrPtr.GetCount(), m_categoryNamesAttrPtr.GetCount());
	for (int i = 0; i < count; ++i){
		Category category;
		category.id = m_categoryIdsAttrPtr[i];
		category.name = m_categoryNamesAttrPtr[i];
		for (int j = 0; j < m_modelCategoryIdsAttrPtr.GetCount(); ++j){
			category.isModelCategory = category.isModelCategory || (m_modelCategoryIdsAttrPtr[j] == category.id);
		}

		retVal.append(category);
	}

	return retVal;
}


IExternalServiceDescription::Descriptions CExternalServiceCatalogComp::GetDescriptions() const
{
	IExternalServiceDescription::Descriptions retVal;

	for (int i = 0; i < m_servicesCompPtr.GetCount(); ++i){
		const IExternalServiceDescription* descriptionPtr = m_servicesCompPtr[i];
		if (descriptionPtr != nullptr){
			retVal.append(descriptionPtr->GetDescription());
		}
	}

	return retVal;
}


} // namespace imtintegration


