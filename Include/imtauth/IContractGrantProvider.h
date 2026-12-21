// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>
#include <QtCore/QList>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtauth
{


/**
	Permissions a grantor gives to a grantee by its contracts.
*/
struct ContractGrant
{
	QByteArray grantorTenantId;
	QByteArray granteeTenantId;
	QByteArrayList permissionIds;
};


typedef QList<ContractGrant> ContractGrants;


/**
	The permissions the contracts in force give to the groups of a user in its organizations, found in the database of
	the contracts: the cost follows the permissions given, not the number of the contracts that give them.
	An allocation counts while its contract and its link are in force and its parties are bound, for the groups its
	grantee chose for it, else for the contract, else for all its contracts of the product (see GetReceivedGroupIds).
	The permissions are the ones of the contracts: what the grantor holds now is not checked here.
*/
class IContractGrantProvider: virtual public istd::IPolymorphic
{
public:
	/**
		The grants to the organizations of a user for its groups, one entry per grantor, grantee and set of permissions.
		\param granteeTenantIds	The organizations of the user.
		\param groupIds			The groups of the user with their parents.
		\param grantorTenantId	The grantor, or empty for all.
		\return False if the grants could not be read.
	*/
	virtual bool GetGrantsInForce(
				const QByteArrayList& granteeTenantIds,
				const QByteArrayList& groupIds,
				const QByteArray& grantorTenantId,
				const QByteArray& productId,
				ContractGrants& grants) const = 0;
};


} // namespace imtauth


