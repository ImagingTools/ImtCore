// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QSet>

// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <imod/CMultiModelDispatcherBase.h>
#include <imod/IModel.h>

// ImtCore includes
#include <imtauth/IContractManager.h>
#include <imtauth/IPartyRoleCatalog.h>
#include <imtauth/ITenantEntityBindingManager.h>
#include <imtauth/ITenantManager.h>
#include <imtbase/IObjectCollection.h>


namespace imtauth
{


/**
	Keeps the permissions given by the templates of the roles of the parties in step with the roles of the organizations
	they give and with the permissions of the organizations. A changed role changes the allocations of every template giving it;
	a removed one is taken out of the templates first. A changed organization gives again what its templates give: a permission
	it may give now joins the allocations. The roles and the organizations are changed through documents and collections alike:
	their collections are followed.
*/
class CPartyRoleTemplateSyncComp:
			public ilog::CLoggerComponentBase,
			protected imod::CMultiModelDispatcherBase
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;
	typedef imod::CMultiModelDispatcherBase BaseClass2;

	I_BEGIN_COMPONENT(CPartyRoleTemplateSyncComp);
		I_ASSIGN(m_roleCollectionCompPtr, "OrganizationRoleCollection", "Roles of the organizations whose changes are followed; without them nothing is followed", false, "RoleCollection");
		I_ASSIGN_TO(m_roleCollectionModelCompPtr, m_roleCollectionCompPtr, false);
		I_ASSIGN(m_tenantCollectionModelCompPtr, "TenantCollection", "Stored organizations, followed for the changes of their permissions", false, "TenantCollection");
		I_ASSIGN(m_partyRoleCatalogCompPtr, "PartyRoleCatalog", "Roles of the parties: their templates give the roles of the organizations", true, "PartyRoleCatalog");
		I_ASSIGN(m_contractManagerCompPtr, "ContractManager", "Contracts: the allocations given by the templates", true, "ContractManager");
		I_ASSIGN(m_bindingManagerCompPtr, "TenantEntityBindingManager", "The organizations of the roles", true, "TenantEntityBindingManager");
		I_ASSIGN(m_tenantManagerCompPtr, "TenantManager", "Organizations: any of them may have given a removed role", true, "TenantManager");
		I_ASSIGN(m_roleEntityTypeAttrPtr, "OrganizationRoleEntityType", "The kind of entity a role is bound to its organization as", true, "Roles");
	I_END_COMPONENT;

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

	// reimplemented (imod::CMultiModelDispatcherBase)
	virtual void OnModelChanged(int modelId, const istd::IChangeable::ChangeSet& changeSet) override;

private:
	enum ModelId
	{
		MI_ROLES,
		MI_TENANTS
	};

	void OnRolesChanged(const istd::IChangeable::ChangeSet& changeSet);

	/**
		Every template of the organization gives again what it gives: the permissions the organization may give changed.
	*/
	void ApplyTenantChange(const QByteArray& tenantId, const QByteArray& userId, const QString& userName);

	/**
		The allocations of the template follow it; the failures are logged with the reason of the change.
	*/
	void ApplyTemplate(const QByteArray& tenantId, const IPartyRoleInfo& partyRole, const QByteArray& userId, const QString& userName, const QString& reason);

	/**
		The organizations the role may be one of: the ones it is bound to while it exists,
		else, after it was removed with its bindings, every organization.
	*/
	QByteArrayList FindTenantIds(const QByteArray& roleId, bool isRemoved) const;

	/**
		The role and the roles of the organization including it, directly or through other roles:
		a template giving any of them gives the permissions of the role.
	*/
	QSet<QByteArray> FindAffectedRoleIds(const QByteArray& tenantId, const QByteArray& roleId) const;

	/**
		The allocations of every template of the organizations giving the role, also through a role including it, follow it;
		a removed role leaves the templates.
	*/
	void ApplyRoleChange(const QByteArray& roleId, bool isRemoved, const QByteArray& userId, const QString& userName);

private:
	I_REF(imtbase::IObjectCollection, m_roleCollectionCompPtr);
	I_REF(imod::IModel, m_roleCollectionModelCompPtr);
	I_REF(imod::IModel, m_tenantCollectionModelCompPtr);
	I_REF(IPartyRoleCatalog, m_partyRoleCatalogCompPtr);
	I_REF(IContractManager, m_contractManagerCompPtr);
	I_REF(ITenantEntityBindingManager, m_bindingManagerCompPtr);
	I_REF(ITenantManager, m_tenantManagerCompPtr);
	I_ATTR(QByteArray, m_roleEntityTypeAttrPtr);
};


} // namespace imtauth


