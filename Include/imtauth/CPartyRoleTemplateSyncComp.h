// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <imod/IModel.h>
#include <imod/TSingleModelObserverBase.h>

// ImtCore includes
#include <imtauth/IContractManager.h>
#include <imtauth/IPartyRoleCatalog.h>
#include <imtauth/ITenantEntityBindingManager.h>
#include <imtauth/ITenantManager.h>
#include <imtauth/ITenantMembershipManager.h>
#include <imtbase/IObjectCollection.h>


namespace imtauth
{


/**
	Keeps the permissions given by the templates of the roles of the parties in step with the roles of the organizations
	they give. A changed role changes the allocations of every template giving it; a removed one is taken out of the
	templates first. The roles are changed through documents and collections alike: their collection is followed.
*/
class CPartyRoleTemplateSyncComp:
			public ilog::CLoggerComponentBase,
			public imod::TSingleModelObserverBase<imtbase::IObjectCollection>
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;
	typedef imod::TSingleModelObserverBase<imtbase::IObjectCollection> BaseClass2;

	I_BEGIN_COMPONENT(CPartyRoleTemplateSyncComp);
		I_ASSIGN(m_roleCollectionCompPtr, "OrganizationRoleCollection", "Roles of the organizations whose changes are followed; without them nothing is followed", false, "RoleCollection");
		I_ASSIGN_TO(m_roleCollectionModelCompPtr, m_roleCollectionCompPtr, false);
		I_ASSIGN(m_partyRoleCatalogCompPtr, "PartyRoleCatalog", "Roles of the parties: their templates give the roles of the organizations", true, "PartyRoleCatalog");
		I_ASSIGN(m_contractManagerCompPtr, "ContractManager", "Contracts: the allocations given by the templates", true, "ContractManager");
		I_ASSIGN(m_bindingManagerCompPtr, "TenantEntityBindingManager", "The organizations of the roles", true, "TenantEntityBindingManager");
		I_ASSIGN(m_tenantManagerCompPtr, "TenantManager", "Organizations: the ones a user owns or created", true, "TenantManager");
		I_ASSIGN(m_membershipManagerCompPtr, "MembershipManager", "Members of the organizations: the ones of the user who removed a role", false, "TenantMembershipManager");
		I_ASSIGN(m_roleEntityTypeAttrPtr, "OrganizationRoleEntityType", "The kind of entity a role is bound to its organization as", true, "Roles");
	I_END_COMPONENT;

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

	// reimplemented (imod::CSingleModelObserverBase)
	virtual void OnUpdate(const istd::IChangeable::ChangeSet& changeSet) override;

private:
	/**
		The organizations the role may be one of: the ones it is bound to while it exists,
		else, after it was removed with its bindings, the ones of the user who removed it.
	*/
	QByteArrayList FindTenantIds(const QByteArray& roleId, const QByteArray& userId) const;

	/**
		The allocations of every template of the organizations giving the role follow it; a removed role leaves the templates.
	*/
	void ApplyRoleChange(const QByteArray& roleId, bool isRemoved, const QByteArray& userId, const QString& userName);

private:
	I_REF(imtbase::IObjectCollection, m_roleCollectionCompPtr);
	I_REF(imod::IModel, m_roleCollectionModelCompPtr);
	I_REF(IPartyRoleCatalog, m_partyRoleCatalogCompPtr);
	I_REF(IContractManager, m_contractManagerCompPtr);
	I_REF(ITenantEntityBindingManager, m_bindingManagerCompPtr);
	I_REF(ITenantManager, m_tenantManagerCompPtr);
	I_REF(ITenantMembershipManager, m_membershipManagerCompPtr);
	I_ATTR(QByteArray, m_roleEntityTypeAttrPtr);
};


} // namespace imtauth


