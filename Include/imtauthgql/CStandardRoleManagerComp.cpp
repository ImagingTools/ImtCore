// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CStandardRoleManagerComp.h>


// Qt includes
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QSet>
#include <QtCore/QUuid>

// ImtCore includes
#include <imtauth/CollectionSelection.h>
#include <imtauth/CProductPermissionSnapshot.h>
#include <imtauth/CRole.h>
#include <imtauth/imtauth.h>
#include <imtauth/IUserGroupInfo.h>
#include <imtauth/IUserInfo.h>
#include <imtauth/TenantEvents.h>
#include <imtbase/COperationContext.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/ProductPermissionCatalog.h>


namespace imtauthgql
{


static const QByteArray s_roleEntityType	= QByteArrayLiteral("Roles");
static const QByteArray s_groupEntityType	= QByteArrayLiteral("UserGroups");

// Never changed: the IDs of the root organizations and of the standard roles are calculated from it
constexpr QUuid s_standardRoleNamespace(0x0f6d1c52, 0x7b0e, 0x4d1a, 0x9c, 0x35, 0x5e, 0x2a, 0x41, 0xd8, 0x6b, 0x97);


// public methods

// reimplemented (imtauth::IStandardRoleManager)

bool CStandardRoleManagerComp::SetUpOrganization(
			const QByteArray& tenantId,
			const QByteArray& productId,
			const QByteArray& languageId,
			bool arePermissionsChosen) const
{
	PublishedProduct product;
	if (!ReadPublishedProduct(productId, product)){
		return false;
	}

	if (product.templates.roles.isEmpty()){
		return true;
	}

	imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(tenantId);
	if (!tenantPtr.IsValid()){
		SendErrorMessage(
					0,
					QStringLiteral("The organization '%1' could not be read: it has no standard roles").arg(tenantId),
					QStringLiteral("CStandardRoleManagerComp"));

		return false;
	}

	if (!arePermissionsChosen){
		QByteArrayList permissions = tenantPtr->GetTenantPermissions();
		QSet<QByteArray> addedPermissions(permissions.cbegin(), permissions.cend());
		for (const imtauth::RoleTemplate& roleTemplate : std::as_const(product.templates.roles)){
			if (roleTemplate.isRootOnly){
				continue;
			}

			for (const QByteArray& permission : roleTemplate.permissions){
				if (!addedPermissions.contains(permission)){
					addedPermissions.insert(permission);
					permissions.append(permission);
				}
			}
		}

		const QByteArray parentTenantId = tenantPtr->GetParentTenantId();
		if (!parentTenantId.isEmpty()){
			permissions = imtauth::RestrictPermissions(permissions, m_tenantManagerCompPtr->GetTenantPermissions(parentTenantId));
		}

		if (!m_tenantManagerCompPtr->SetTenantPermissions(tenantId, permissions)){
			SendErrorMessage(
						0,
						QStringLiteral("The organization '%1' could not get the permissions of the standard roles").arg(tenantId),
						QStringLiteral("CStandardRoleManagerComp"));

			return false;
		}

		tenantPtr->SetTenantPermissions(permissions);
	}

	return CreateRoles(
				*tenantPtr,
				product,
				languageId);
}


bool CStandardRoleManagerComp::AddDefaultRoles(const QByteArray& tenantId, imtauth::IUserInfo& user) const
{
	bool retVal = false;
	const QList<PublishedProduct> products = ReadProductsWithDefaultRole();
	for (const PublishedProduct& product : products){
		// The role may have been removed or taken out of the organization: the organization decided so
		const QByteArray roleUuid = CalculateRoleUuid(
					tenantId,
					product.productId,
					product.templates.defaultRoleId);
		if (!m_bindingManagerCompPtr->HasBinding(tenantId, s_roleEntityType, roleUuid)){
			continue;
		}

		if (!HasRoleInTenant(tenantId, product.productId, user)){
			user.AddRole(product.productId, roleUuid);
			retVal = true;
		}
	}

	return retVal;
}


QByteArray CStandardRoleManagerComp::EnsureRootOrganization(const QByteArray& productId) const
{
	PublishedProduct product;
	if (!ReadPublishedProduct(productId, product) || product.templates.rootOrganizationName.isEmpty()){
		return QByteArray();
	}

	if (!m_superuserProviderCompPtr.IsValid() || !m_userCollectionCompPtr.IsValid()){
		return QByteArray();
	}

	// Without the superuser nobody could use the organization: the next publication tries it again
	const QByteArrayList superuserIds = imtauth::CollectionSelection::SelectIds(
				*m_userCollectionCompPtr,
				imtauth::CollectionSelection::ColumnEquals("Id", m_superuserProviderCompPtr->GetSuperuserId()),
				{"Id"});
	if (superuserIds.size() != 1){
		return QByteArray();
	}

	const QByteArray& superuserId = superuserIds.first();
	const QByteArray rootTenantId = CalculateRootTenantId(productId);
	bool isCreated = false;
	if (!m_tenantManagerCompPtr->EnsureRootTenant(
				rootTenantId,
				product.templates.rootOrganizationName,
				superuserId,
				product.permissions,
				isCreated)){
		return QByteArray();
	}

	if (!isCreated){
		return rootTenantId;
	}

	if (m_membershipManagerCompPtr->AddMembership(superuserId, rootTenantId).isEmpty()){
		SendErrorMessage(
					0,
					QStringLiteral("The superuser could not be made a member of the root organization '%1'").arg(rootTenantId),
					QStringLiteral("CStandardRoleManagerComp"));
	}

	const imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(rootTenantId);
	if (tenantPtr.IsValid()){
		CreateRoles(
					*tenantPtr,
					product,
					QByteArray());
	}

	return rootTenantId;
}


// protected methods

// reimplemented (icomp::CComponentBase)

void CStandardRoleManagerComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	if (m_membershipManagerModelCompPtr.IsValid()){
		BaseClass2::RegisterModel(m_membershipManagerModelCompPtr.GetPtr());
	}
}


void CStandardRoleManagerComp::OnComponentDestroyed()
{
	BaseClass2::UnregisterAllModels();

	BaseClass::OnComponentDestroyed();
}


// reimplemented (imod::CMultiModelDispatcherBase)

void CStandardRoleManagerComp::OnModelChanged(int /*modelId*/, const istd::IChangeable::ChangeSet& changeSet)
{
	const auto events = imtauth::TenantEvent::GetEvents(changeSet);
	for (const QVariantMap& event : events){
		if (event.value(imtauth::TenantEvent::s_type).toString() == imtauth::TenantEvent::s_membershipAdded){
			AssignDefaultRolesToMember(
						event.value(imtauth::TenantEvent::s_userId).toByteArray(),
						event.value(imtauth::TenantEvent::s_tenantId).toByteArray());
		}
	}
}


// private methods

bool CStandardRoleManagerComp::ReadPublishedProduct(const QByteArray& productId, PublishedProduct& product) const
{
	product = PublishedProduct();
	if (productId.isEmpty() || !m_snapshotCollectionCompPtr.IsValid()){
		return true;
	}

	bool isRead = false;
	imtbase::IObjectCollection::DataPtr dataPtr;
	const imtauth::CProductPermissionSnapshot* snapshotPtr = imtauth::GetProductPermissionSnapshot(
				*m_snapshotCollectionCompPtr,
				productId,
				dataPtr,
				&isRead);
	if (!isRead){
		SendErrorMessage(
					0,
					QStringLiteral("The role templates of the product '%1' could not be read").arg(productId),
					QStringLiteral("CStandardRoleManagerComp"));

		return false;
	}

	return snapshotPtr == nullptr || ParseSnapshot(*snapshotPtr, product);
}


QList<CStandardRoleManagerComp::PublishedProduct> CStandardRoleManagerComp::ReadProductsWithDefaultRole() const
{
	QList<PublishedProduct> retVal;
	if (!m_snapshotCollectionCompPtr.IsValid()){
		return retVal;
	}

	// One entry per product connected to this server
	const QByteArrayList snapshotIds = m_snapshotCollectionCompPtr->GetElementIds();
	for (const QByteArray& snapshotId : snapshotIds){
		imtbase::IObjectCollection::DataPtr dataPtr;
		const imtauth::CProductPermissionSnapshot* snapshotPtr = m_snapshotCollectionCompPtr->GetObjectData(snapshotId, dataPtr)
					? dynamic_cast<const imtauth::CProductPermissionSnapshot*>(dataPtr.GetPtr())
					: nullptr;

		PublishedProduct product;
		if (snapshotPtr != nullptr && ParseSnapshot(*snapshotPtr, product) && !product.templates.defaultRoleId.isEmpty()){
			retVal.append(product);
		}
	}

	return retVal;
}


bool CStandardRoleManagerComp::ParseSnapshot(const imtauth::CProductPermissionSnapshot& snapshot, PublishedProduct& product) const
{
	product = PublishedProduct();
	product.productId = snapshot.GetProductId();

	const QJsonObject treeObject = QJsonDocument::fromJson(snapshot.GetTree()).object();
	const QJsonValue templatesValue = treeObject.value(imtauth::CProductPermissionSnapshot::s_roleTemplatesKey);
	if (!templatesValue.isObject()){
		return true;
	}

	sdl::V1_0::imtauth::CPermissionTree tree;
	sdl::V1_0::imtauth::CRoleTemplateSet templates;
	if (!tree.ReadFromJsonObject(treeObject) || !templates.ReadFromJsonObject(templatesValue.toObject())){
		SendErrorMessage(
					0,
					QStringLiteral("The role templates of the product '%1' are not valid").arg(product.productId),
					QStringLiteral("CStandardRoleManagerComp"));

		return false;
	}

	// What is managed inside an organization is held by the membership, never by a role
	QSet<QByteArray> knownPermissions;
	const auto addPermission = [&product, &knownPermissions](const QByteArray& permission)
	{
		if (!knownPermissions.contains(permission) && !imtauth::IsOrganizationInternalPermission(permission)){
			knownPermissions.insert(permission);
			product.permissions.append(permission);
		}
	};

	if (tree.groups){
		const auto groups = tree.groups->ToList();
		for (const sdl::V1_0::imtauth::CPermissionGroup& group : groups){
			if (!group.entries){
				continue;
			}

			const auto entries = group.entries->ToList();
			for (const sdl::V1_0::imtauth::CPermissionEntry& entry : entries){
				if (entry.permissionId){
					addPermission(*entry.permissionId);
				}
			}
		}
	}

	if (m_permissionTreeCompPtr.IsValid()){
		const QByteArrayList serverPermissions = imtlic::CollectProductPermissions(*m_permissionTreeCompPtr);
		for (const QByteArray& permission : serverPermissions){
			addPermission(permission);
		}
	}

	// A product gives nothing that is neither in its tree nor a permission of this server
	const auto selectKnown = [&knownPermissions](const QByteArrayList& permissions)
	{
		QByteArrayList retVal;
		for (const QByteArray& permission : permissions){
			if (knownPermissions.contains(permission)){
				retVal.append(permission);
			}
		}

		return retVal;
	};

	const auto roles = templates.roles ? templates.roles->ToList() : QList<sdl::V1_0::imtauth::CRoleTemplate>();
	for (const sdl::V1_0::imtauth::CRoleTemplate& role : roles){
		imtauth::RoleTemplate roleTemplate;
		roleTemplate.roleId = role.roleId.value_or(QByteArray());
		roleTemplate.isRootOnly = role.rootOnly.value_or(false);
		roleTemplate.permissions = role.permissions ? selectKnown(role.permissions->ToList()) : QByteArrayList();
		roleTemplate.rootPermissions = role.rootPermissions ? selectKnown(role.rootPermissions->ToList()) : QByteArrayList();

		if (role.names){
			const auto names = role.names->ToList();
			for (const sdl::V1_0::imtauth::CRoleTemplateName& name : names){
				roleTemplate.names.append({name.languageId.value_or(QByteArray()), name.name.value_or(QString())});
			}
		}

		product.templates.roles.append(roleTemplate);
	}

	product.templates.defaultRoleId = templates.defaultRoleId.value_or(QByteArray());
	product.templates.rootOrganizationName = templates.rootOrganizationName.value_or(QString());

	return true;
}


void CStandardRoleManagerComp::AssignDefaultRolesToMember(const QByteArray& userId, const QByteArray& tenantId) const
{
	if (!m_userCollectionCompPtr.IsValid()){
		return;
	}

	// The owner holds everything the organization may give, also without a role
	const imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(tenantId);
	if (!tenantPtr.IsValid() || tenantPtr->GetOwnerId() == userId){
		return;
	}

	imtbase::IObjectCollection::DataPtr dataPtr;
	imtauth::IUserInfo* userPtr = m_userCollectionCompPtr->GetObjectData(userId, dataPtr) ? dynamic_cast<imtauth::IUserInfo*>(dataPtr.GetPtr()) : nullptr;
	if (userPtr == nullptr || !AddDefaultRoles(tenantId, *userPtr)){
		return;
	}

	if (m_userCollectionCompPtr->SetObjectData(userId, *userPtr)){
		SendInfoMessage(
					0,
					QStringLiteral("The new member '%1' of the organization '%2' got the default role").arg(userId, tenantId),
					QStringLiteral("CStandardRoleManagerComp"));
	}
	else{
		SendErrorMessage(
					0,
					QStringLiteral("The new member '%1' of the organization '%2' could not get the default role").arg(userId, tenantId),
					QStringLiteral("CStandardRoleManagerComp"));
	}
}


bool CStandardRoleManagerComp::HasRoleInTenant(const QByteArray& tenantId, const QByteArray& productId, const imtauth::IUserInfo& user) const
{
	const auto isBound = [this, &tenantId](const QByteArray& entityType, const QByteArray& entityId)
	{
		// What cannot be read may be a role: nothing is added then
		bool isRead = false;

		return m_bindingManagerCompPtr->HasBinding(tenantId, entityType, entityId, &isRead) || !isRead;
	};

	const QByteArrayList roleIds = user.GetRoles(productId);
	for (const QByteArray& roleId : roleIds){
		if (isBound(s_roleEntityType, roleId)){
			return true;
		}
	}

	if (!m_groupCollectionCompPtr.IsValid()){
		return false;
	}

	// The groups of the organization give their own roles and those of the groups above them
	QSet<QByteArray> visitedGroupIds;
	QByteArrayList pendingGroupIds = user.GetGroups();
	while (!pendingGroupIds.isEmpty()){
		const QByteArray groupId = pendingGroupIds.takeFirst();
		if (visitedGroupIds.contains(groupId)){
			continue;
		}

		visitedGroupIds.insert(groupId);
		if (!isBound(s_groupEntityType, groupId)){
			continue;
		}

		imtbase::IObjectCollection::DataPtr dataPtr;
		const imtauth::IUserGroupInfo* groupPtr = m_groupCollectionCompPtr->GetObjectData(groupId, dataPtr)
					? dynamic_cast<const imtauth::IUserGroupInfo*>(dataPtr.GetPtr())
					: nullptr;
		if (groupPtr == nullptr || !groupPtr->GetRoles(productId).isEmpty()){
			return true;
		}

		pendingGroupIds.append(groupPtr->GetParentGroups());
	}

	return false;
}


bool CStandardRoleManagerComp::CreateRoles(
			const imtauth::ITenantInfo& tenant,
			const PublishedProduct& product,
			const QByteArray& languageId) const
{
	if (!m_roleCollectionCompPtr.IsValid()){
		return false;
	}

	const QByteArray tenantId = tenant.GetTenantId();
	const bool isRootTenant = tenantId == CalculateRootTenantId(product.productId);
	const QByteArrayList tenantPermissions = tenant.GetTenantPermissions();

	// Binds the roles to the organization
	imtbase::COperationContext operationContext;
	operationContext.SetTenantId(tenantId);

	bool retVal = true;
	QList<QSet<QByteArray>> createdPermissionSets;
	for (const imtauth::RoleTemplate& roleTemplate : product.templates.roles){
		if (roleTemplate.isRootOnly && !isRootTenant){
			continue;
		}

		const QByteArrayList templatePermissions = isRootTenant ? roleTemplate.permissions + roleTemplate.rootPermissions : roleTemplate.permissions;
		const QByteArrayList permissions = imtauth::RestrictPermissions(templatePermissions, tenantPermissions);
		const QSet<QByteArray> permissionSet(permissions.cbegin(), permissions.cend());

		// An organization with few permissions would get the same role under several names
		const bool isDefaultRole = roleTemplate.roleId == product.templates.defaultRoleId;
		if (permissions.isEmpty() || (createdPermissionSets.contains(permissionSet) && !isDefaultRole)){
			continue;
		}

		QString name = roleTemplate.names.isEmpty() ? QString::fromUtf8(roleTemplate.roleId) : roleTemplate.names.first().name;
		for (const imtauth::RoleTemplateName& templateName : roleTemplate.names){
			if (templateName.languageId == languageId){
				name = templateName.name;
				break;
			}
		}

		const QByteArray roleUuid = CalculateRoleUuid(
					tenantId,
					product.productId,
					roleTemplate.roleId);

		imtauth::CIdentifiableRoleInfo role;
		role.SetObjectUuid(roleUuid);
		role.SetRoleId(roleTemplate.roleId);
		role.SetRoleName(name);
		role.SetProductId(product.productId);
		role.SetLocalPermissions(permissions);

		const QByteArray storedId = m_roleCollectionCompPtr->InsertNewObject(
					QByteArrayLiteral("Role"),
					name,
					QString(),
					&role,
					roleUuid,
					nullptr,
					nullptr,
					&operationContext);
		if (storedId.isEmpty()){
			SendErrorMessage(
						0,
						QStringLiteral("The standard role '%1' of the organization '%2' could not be created").arg(roleTemplate.roleId, tenantId),
						QStringLiteral("CStandardRoleManagerComp"));

			retVal = false;

			continue;
		}

		createdPermissionSets.append(permissionSet);
	}

	return retVal;
}


// private static methods

QByteArray CStandardRoleManagerComp::CalculateRootTenantId(const QByteArray& productId)
{
	return QUuid::createUuidV5(s_standardRoleNamespace, productId).toByteArray(QUuid::WithoutBraces);
}


QByteArray CStandardRoleManagerComp::CalculateRoleUuid(const QByteArray& tenantId, const QByteArray& productId, const QByteArray& roleId)
{
	return QUuid::createUuidV5(s_standardRoleNamespace, tenantId + '/' + productId + '/' + roleId).toByteArray(QUuid::WithoutBraces);
}


} // namespace imtauthgql

