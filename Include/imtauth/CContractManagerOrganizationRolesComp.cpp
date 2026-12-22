// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CContractManagerOrganizationRolesComp.h>


// Qt includes
#include <QtCore/QHash>
#include <QtCore/QSet>

// STL includes
#include <algorithm>

// ImtCore includes
#include <imtauth/IRole.h>


namespace imtauth
{


// protected methods

bool CContractManagerOrganizationRolesComp::ReadOrganizationRoles(
			const QByteArray& tenantId,
			const QByteArray& productId,
			QList<OrganizationRole>& roles,
			QString& errorMessage,
			const QByteArrayList* roleIdsPtr) const
{
	roles.clear();
	if (!m_organizationRoleCollectionCompPtr.IsValid()){
		errorMessage = QStringLiteral("The roles of the organizations are not available");

		return false;
	}

	struct StoredRole
	{
		bool isOfProduct = false;
		OrganizationRole role;
		QByteArrayList includedRoleIds;
	};

	const QByteArrayList tenantRoleIds = m_bindingManagerCompPtr->GetEntityIds(tenantId, QByteArrayLiteral("Roles"));
	const QSet<QByteArray> tenantRoleIdSet(tenantRoleIds.begin(), tenantRoleIds.end());

	// Each role is read once, and only when it is asked for or included: the others are not read at all
	QHash<QByteArray, StoredRole> storedRoles;
	auto readRole = [&](const QByteArray& roleId) -> const StoredRole& {
		auto storedIter = storedRoles.find(roleId);
		if (storedIter != storedRoles.end()){
			return *storedIter;
		}

		StoredRole stored;
		imtbase::IObjectCollection::DataPtr dataPtr;
		const IRole* organizationRolePtr = tenantRoleIdSet.contains(roleId) && m_organizationRoleCollectionCompPtr->GetObjectData(roleId, dataPtr)
					? dynamic_cast<const IRole*>(dataPtr.GetPtr()) : nullptr;
		if (organizationRolePtr != nullptr && organizationRolePtr->GetProductId() == productId){
			stored.isOfProduct = true;
			stored.role.roleId = roleId;
			stored.role.name = organizationRolePtr->GetRoleName();
			stored.role.description = organizationRolePtr->GetRoleDescription();
			stored.role.permissionIds = organizationRolePtr->GetLocalPermissions();
			stored.includedRoleIds = organizationRolePtr->GetIncludedRoles();
		}

		return *storedRoles.insert(roleId, stored);
	};

	for (const QByteArray& roleId : (roleIdsPtr != nullptr) ? *roleIdsPtr : tenantRoleIds){
		const StoredRole stored = readRole(roleId);
		if (!stored.isOfProduct){
			continue;
		}

		OrganizationRole role = stored.role;

		// Walked with a visited set: a cycle of the included roles must not loop
		QByteArrayList pendingRoleIds = stored.includedRoleIds;
		QSet<QByteArray> visitedRoleIds = {roleId};
		while (!pendingRoleIds.isEmpty()){
			const QByteArray includedRoleId = pendingRoleIds.takeFirst();
			if (visitedRoleIds.contains(includedRoleId)){
				continue;
			}

			visitedRoleIds.insert(includedRoleId);
			const StoredRole included = readRole(includedRoleId);
			if (included.isOfProduct){
				role.permissionIds += included.role.permissionIds;
				pendingRoleIds += included.includedRoleIds;
			}
		}

		role.permissionIds.removeAll(QByteArray());
		std::sort(role.permissionIds.begin(), role.permissionIds.end());
		role.permissionIds.erase(std::unique(role.permissionIds.begin(), role.permissionIds.end()), role.permissionIds.end());
		roles.append(role);
	}

	return true;
}


} // namespace imtauth

