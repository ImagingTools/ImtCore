// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <istd/IChangeable.h>

// ImtCore includes
#include <imtauth/IContractTypeInfo.h>


namespace imtauth
{


/**
	Catalog of the types of contracts: the system types and the types of the organizations.
	The roles of the parties an organization sets for a system type are kept in the collection of the types:
	a record of the organization with the id "<system type id>@<tenant id>", never listed as a type of its own.
	\ingroup Tenant
*/
class IContractTypeCatalog: virtual public istd::IChangeable
{
public:
	/**
		\param isReadPtr [optional] False when the types of the organization could not be read.
	*/
	virtual ContractTypeInfoList GetTypes(const QByteArray& tenantId, bool includeArchived, bool* isReadPtr = nullptr) const = 0;

	/**
		\return Null when there is no such type or it could not be read.
	*/
	virtual IContractTypeInfoUniquePtr GetType(const QByteArray& typeId) const = 0;

	/**
		The type as the organization uses it: one of its own types, or a system type with the roles of the parties the organization set for it.
		\return Null for a type of another organization, or when there is no such type or it could not be read.
	*/
	virtual IContractTypeInfoUniquePtr GetTenantType(const QByteArray& tenantId, const QByteArray& typeId) const = 0;

	/**
		The organization sets its own roles of the parties for a system type: the slots and the role in the center of the links.
		The rest of the system type stays as it is; the roles of the system type for the organization again remove the setting.
	*/
	virtual bool SetTypeRoles(
				const QByteArray& tenantId,
				const QByteArray& typeId,
				const IContractInfo::RoleSlots& roleSlots,
				const QByteArray& starRoleId,
				QString& errorMessage) = 0;

	/**
		The system type has its own roles of the parties again for the organization.
	*/
	virtual bool ResetTypeRoles(const QByteArray& tenantId, const QByteArray& typeId, QString& errorMessage) = 0;
	virtual QByteArray CreateType(const IContractTypeInfo& type, QString& errorMessage) = 0;
	virtual bool UpdateType(const IContractTypeInfo& type, QString& errorMessage) = 0;
	virtual bool SetTypeArchived(const QByteArray& tenantId, const QByteArray& typeId, bool isArchived, QString& errorMessage) = 0;
};


} // namespace imtauth


