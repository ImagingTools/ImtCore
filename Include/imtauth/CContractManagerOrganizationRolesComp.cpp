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

bool CContractManagerOrganizationRolesComp::ReadOrganizationRoles(const QByteArray& tenantId, const QByteArray& productId, QList<OrganizationRole>& roles, QString& errorMessage) const
{
	roles.clear();
	if (!m_organizationRoleCollectionCompPtr.IsValid()){
		errorMessage = QStringLiteral("The roles of the organizations are not available");

		return false;
	}

	struct StoredRole
	{
		OrganizationRole role;
		QByteArrayList includedRoleIds;
	};

	// The roles of the organization are read once: the included ones are taken from them, not read again
	QHash<QByteArray, StoredRole> storedRoles;
	QByteArrayList roleIds;
	for (const QByteArray& roleId : m_bindingManagerCompPtr->GetEntityIds(tenantId, QByteArrayLiteral("Roles"))){
		imtbase::IObjectCollection::DataPtr dataPtr;
		const IRole* organizationRolePtr = m_organizationRoleCollectionCompPtr->GetObjectData(roleId, dataPtr) ? dynamic_cast<const IRole*>(dataPtr.GetPtr()) : nullptr;
		if (organizationRolePtr == nullptr || organizationRolePtr->GetProductId() != productId){
			continue;
		}

		StoredRole stored;
		stored.role.roleId = roleId;
		stored.role.name = organizationRolePtr->GetRoleName();
		stored.role.description = organizationRolePtr->GetRoleDescription();
		stored.role.permissionIds = organizationRolePtr->GetLocalPermissions();
		stored.includedRoleIds = organizationRolePtr->GetIncludedRoles();
		storedRoles.insert(roleId, stored);
		roleIds.append(roleId);
	}

	for (const QByteArray& roleId : std::as_const(roleIds)){
		OrganizationRole role = storedRoles.value(roleId).role;

		// Walked with a visited set: a cycle of the included roles must not loop
		QByteArrayList pendingRoleIds = storedRoles.value(roleId).includedRoleIds;
		QSet<QByteArray> visitedRoleIds = {roleId};
		while (!pendingRoleIds.isEmpty()){
			const QByteArray includedRoleId = pendingRoleIds.takeFirst();
			if (visitedRoleIds.contains(includedRoleId) || !storedRoles.contains(includedRoleId)){
				continue;
			}

			visitedRoleIds.insert(includedRoleId);
			const StoredRole& included = storedRoles[includedRoleId];
			role.permissionIds += included.role.permissionIds;
			pendingRoleIds += included.includedRoleIds;
		}

		role.permissionIds.removeAll(QByteArray());
		std::sort(role.permissionIds.begin(), role.permissionIds.end());
		role.permissionIds.erase(std::unique(role.permissionIds.begin(), role.permissionIds.end()), role.permissionIds.end());
		roles.append(role);
	}

	return true;
}


} // namespace imtauth

