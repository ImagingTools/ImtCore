// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <istd/IChangeable.h>

// ImtCore includes
#include <imtauth/IPartyRoleInfo.h>


namespace imtauth
{


/**
	Catalog of the roles of the parties: the system roles and the roles of the organizations.
	\ingroup Tenant
*/
class IPartyRoleCatalog: virtual public istd::IChangeable
{
public:
	/**
		The system roles and the roles of the organization. A system role comes with the template the organization set
		for it (GetTenantRole); without a tenant the system roles have no template.
		\param isReadPtr [optional] False when the roles of the organization could not be read.
	*/
	virtual PartyRoleInfoList GetRoles(const QByteArray& tenantId, bool includeArchived, bool* isReadPtr = nullptr) const = 0;

	/**
		The role as it is defined: a system role without a template of an organization.
		\return Null when there is no such role or it could not be read.
	*/
	virtual IPartyRoleInfoUniquePtr GetRole(const QByteArray& roleId) const = 0;

	/**
		The role as the organization gives its template: one of its own roles, or a system role with the template
		the organization set for it. Every organization has its own template of a system role.
		\return Null for a role of another organization, an unknown one or one that could not be read.
	*/
	virtual IPartyRoleInfoUniquePtr GetTenantRole(const QByteArray& tenantId, const QByteArray& roleId) const = 0;

	/**
		Set the template of a role for the organization: of one of its own roles, or its template of a system role.
		The rest of the role stays.
		\param productId The product the template is given in.
		\param grantedRoleIds The roles of the organization a party in the role receives.
		\param isAutoGiven The template is given by itself when the organization signs a contract.
	*/
	virtual bool SetRoleTemplate(
				const QByteArray& tenantId,
				const QByteArray& roleId,
				const QByteArray& productId,
				const QByteArrayList& grantedRoleIds,
				bool isAutoGiven,
				QString& errorMessage) = 0;

	/**
		Create a role of the organization that owns \c role.
		\return The id of the role, empty when refused.
	*/
	virtual QByteArray CreateRole(const IPartyRoleInfo& role, QString& errorMessage) = 0;

	/**
		Change a role of an organization; the owner and the id stay.
	*/
	virtual bool UpdateRole(const IPartyRoleInfo& role, QString& errorMessage) = 0;

	/**
		An archived role is not offered for new contracts; the contracts using it keep it.
	*/
	virtual bool SetRoleArchived(const QByteArray& tenantId, const QByteArray& roleId, bool isArchived, QString& errorMessage) = 0;
};


} // namespace imtauth


