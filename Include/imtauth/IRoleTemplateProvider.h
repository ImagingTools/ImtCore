// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <istd/IPolymorphic.h>

// ImtCore includes
#include <imtauth/RoleTemplates.h>


namespace imtlic
{
	class IProductInfo;
}


namespace imtauth
{


/**
	The roles of a product for its new organizations, on the side of the product.
	The server of the product publishes them to the authorization server together with its permission tree.
*/
class IRoleTemplateProvider: virtual public istd::IPolymorphic
{
public:
	/**
		Get the templates, checked against the permission tree of the product.
		\param productInfo The product, with its own permissions only.
		\return False with the reason if the templates are not valid: none of them may be used then.
	*/
	virtual bool GetRoleTemplates(
				imtlic::IProductInfo& productInfo,
				RoleTemplateSet& templates,
				QString& errorMessage) const = 0;
};


} // namespace imtauth

