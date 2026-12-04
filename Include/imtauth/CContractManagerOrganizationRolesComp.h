// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauth/CContractManagerProductScopeComp.h>
#include <imtauth/ITenantEntityBindingManager.h>
#include <imtbase/IObjectCollection.h>


namespace imtauth
{


/**
	The roles of the organizations a contract manager gives by the templates of the roles of the parties,
	and the organizations its groups and roles are bound to.
*/
class CContractManagerOrganizationRolesComp: public CContractManagerProductScopeComp
{
public:
	typedef CContractManagerProductScopeComp BaseClass;

	I_BEGIN_BASE_COMPONENT(CContractManagerOrganizationRolesComp);
		I_ASSIGN(m_bindingManagerCompPtr, "TenantEntityBindingManager", "The organizations of the groups and of the roles", true, "TenantEntityBindingManager");
		I_ASSIGN(m_organizationRoleCollectionCompPtr, "OrganizationRoleCollection", "Roles of the organizations: the template of a role of the parties gives them", false, "RoleCollection");
	I_END_COMPONENT;

protected:
	/**
		A role of an organization in a product with all of its permissions: its own ones and the ones of its included roles.
	*/
	struct OrganizationRole
	{
		QByteArray roleId;
		QString name;
		QString description;
		QByteArrayList permissionIds;
	};

	/**
		The roles of the organization in the product; an included role of another organization or product adds nothing.
		\param roleIdsPtr [optional] Only these roles, in this order: the others are not read. All roles of the organization when null.
	*/
	bool ReadOrganizationRoles(
				const QByteArray& tenantId,
				const QByteArray& productId,
				QList<OrganizationRole>& roles,
				QString& errorMessage,
				const QByteArrayList* roleIdsPtr = nullptr) const;

protected:
	I_REF(ITenantEntityBindingManager, m_bindingManagerCompPtr);
	I_REF(imtbase::IObjectCollection, m_organizationRoleCollectionCompPtr);
};


} // namespace imtauth


