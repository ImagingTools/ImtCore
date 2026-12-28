// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <imod/CMultiModelDispatcherBase.h>
#include <imod/IModel.h>

// ImtCore includes
#include <imtauth/IStandardRoleManager.h>
#include <imtauth/ISuperuserProvider.h>
#include <imtauth/ITenantEntityBindingManager.h>
#include <imtauth/ITenantManager.h>
#include <imtauth/ITenantMembershipManager.h>
#include <imtauth/RoleTemplates.h>
#include <imtbase/IObjectCollection.h>
#include <imtlic/IProductInfo.h>


namespace imtauth
{
	class CProductPermissionSnapshot;
	class ITenantInfo;
}


namespace imtauthgql
{


/**
	Creates the standard roles of the products in new organizations and gives the default role to new members.
	The templates are read from the permission trees the products published. The members are followed, so it does not matter how
	a user joins: created in the organization, by an invitation or put in by an administrator.
	The IDs of the root organization and of the roles are calculated: a repeated request creates nothing twice, and what was
	removed does not come back.
*/
class CStandardRoleManagerComp:
			public ilog::CLoggerComponentBase,
			virtual public imtauth::IStandardRoleManager,
			protected imod::CMultiModelDispatcherBase
{
public:
	using BaseClass		= ilog::CLoggerComponentBase;
	using BaseClass2	= imod::CMultiModelDispatcherBase;

	I_BEGIN_COMPONENT(CStandardRoleManagerComp);
		I_REGISTER_INTERFACE(imtauth::IStandardRoleManager);
		I_ASSIGN(m_snapshotCollectionCompPtr, "SnapshotCollection", "Permission trees the products published, with their role templates; without them nothing is created", false, "SnapshotCollection");
		I_ASSIGN(m_permissionTreeCompPtr, "PermissionTree", "Permissions of this server, given to the root organization with those of the product", false, "PermissionTree");
		I_ASSIGN(m_roleCollectionCompPtr, "RoleCollection", "Roles of all organizations", false, "RoleCollection");
		I_ASSIGN(m_userCollectionCompPtr, "UserCollection", "Users, the new members among them", false, "UserCollection");
		I_ASSIGN(m_groupCollectionCompPtr, "GroupCollection", "Groups: a member who has a role by a group needs no default role", false, "GroupCollection");
		I_ASSIGN(m_tenantManagerCompPtr, "TenantManager", "Organizations", true, "TenantManager");
		I_ASSIGN(m_membershipManagerCompPtr, "MembershipManager", "Members of the organizations", true, "MembershipManager");
		I_ASSIGN_TO(m_membershipManagerModelCompPtr, m_membershipManagerCompPtr, true);
		I_ASSIGN(m_bindingManagerCompPtr, "TenantEntityBindingManager", "Tells which roles and groups belong to an organization", true, "TenantEntityBindingManager");
		I_ASSIGN(m_superuserProviderCompPtr, "SuperuserProvider", "The owner of the root organization; without it no root organization is created", false, "SuperuserProvider");
	I_END_COMPONENT;

	// reimplemented (imtauth::IStandardRoleManager)
	virtual bool SetUpOrganization(
				const QByteArray& tenantId,
				const QByteArray& productId,
				const QByteArray& languageId,
				bool arePermissionsChosen) const override;
	virtual bool AddDefaultRoles(const QByteArray& tenantId, imtauth::IUserInfo& user) const override;
	virtual QByteArray EnsureRootOrganization(const QByteArray& productId) const override;

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

	// reimplemented (imod::CMultiModelDispatcherBase)
	virtual void OnModelChanged(int modelId, const istd::IChangeable::ChangeSet& changeSet) override;

private:
	/**
		What a product published: its templates and the permissions of its tree.
	*/
	struct PublishedProduct
	{
		QByteArray productId;
		imtauth::RoleTemplateSet templates;
		QByteArrayList permissions;
	};

	/**
		\return False if the storage could not be read. A product without templates is read with an empty set.
	*/
	bool ReadPublishedProduct(const QByteArray& productId, PublishedProduct& product) const;
	QList<PublishedProduct> ReadProductsWithDefaultRole() const;

	/**
		Read the templates of a snapshot. Permissions that are neither in the tree of the product nor in the one of this server are left out.
	*/
	bool ParseSnapshot(const imtauth::CProductPermissionSnapshot& snapshot, PublishedProduct& product) const;

	void AssignDefaultRolesToMember(const QByteArray& userId, const QByteArray& tenantId) const;
	bool HasRoleInTenant(const QByteArray& tenantId, const QByteArray& productId, const imtauth::IUserInfo& user) const;

	bool CreateRoles(
				const imtauth::ITenantInfo& tenant,
				const PublishedProduct& product,
				const QByteArray& languageId) const;

	static QByteArray CalculateRootTenantId(const QByteArray& productId);
	static QByteArray CalculateRoleUuid(const QByteArray& tenantId, const QByteArray& productId, const QByteArray& roleId);

private:
	I_REF(imtbase::IObjectCollection, m_snapshotCollectionCompPtr);
	I_REF(imtlic::IProductInfo, m_permissionTreeCompPtr);
	I_REF(imtbase::IObjectCollection, m_roleCollectionCompPtr);
	I_REF(imtbase::IObjectCollection, m_userCollectionCompPtr);
	I_REF(imtbase::IObjectCollection, m_groupCollectionCompPtr);
	I_REF(imtauth::ITenantManager, m_tenantManagerCompPtr);
	I_REF(imtauth::ITenantMembershipManager, m_membershipManagerCompPtr);
	I_REF(imod::IModel, m_membershipManagerModelCompPtr);
	I_REF(imtauth::ITenantEntityBindingManager, m_bindingManagerCompPtr);
	I_REF(imtauth::ISuperuserProvider, m_superuserProviderCompPtr);
};


} // namespace imtauthgql

