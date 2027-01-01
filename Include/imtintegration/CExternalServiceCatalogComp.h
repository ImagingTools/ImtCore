// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <icomp/CComponentBase.h>

// ImtCore includes
#include <imtintegration/IExternalServiceCatalog.h>


namespace imtintegration
{


/**
	Catalog of the external services of the product.
	The lists of the category IDs and names are matched by index.

	\ingroup imtintegration
*/
class CExternalServiceCatalogComp: public icomp::CComponentBase, virtual public IExternalServiceCatalog
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CExternalServiceCatalogComp);
		I_REGISTER_INTERFACE(IExternalServiceCatalog);
		I_ASSIGN_MULTI_0(m_categoryIdsAttrPtr, "CategoryIds", "IDs of the categories in the order of the page", true);
		I_ASSIGN_MULTI_0(m_categoryNamesAttrPtr, "CategoryNames", "Names of the categories", true);
		I_ASSIGN_MULTI_0(m_modelCategoryIdsAttrPtr, "ModelCategoryIds", "Categories whose services are language models", false);
		I_ASSIGN_MULTI_0(m_servicesCompPtr, "Services", "Services known to the product", true);
	I_END_COMPONENT;

	// reimplemented (imtintegration::IExternalServiceCatalog)
	virtual Categories GetCategories() const override;
	virtual IExternalServiceDescription::Descriptions GetDescriptions() const override;

private:
	I_MULTIATTR(QByteArray, m_categoryIdsAttrPtr);
	I_MULTITEXTATTR(m_categoryNamesAttrPtr);
	I_MULTIATTR(QByteArray, m_modelCategoryIdsAttrPtr);
	I_MULTIREF(IExternalServiceDescription, m_servicesCompPtr);
};


} // namespace imtintegration


