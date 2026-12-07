// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CPartyRoleTemplateSyncComp.h>


// Qt includes
#include <QtCore/QHash>

// ImtCore includes
#include <imtauth/IRole.h>
#include <imtbase/ICollectionInfo.h>
#include <imtbase/IOperationContext.h>


namespace imtauth
{


// protected methods

// reimplemented (icomp::CComponentBase)

void CPartyRoleTemplateSyncComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	// A server without the roles of the organizations has no templates giving them
	if (!m_roleCollectionModelCompPtr.IsValid()){
		return;
	}

	BaseClass2::RegisterModel(m_roleCollectionModelCompPtr.GetPtr(), MI_ROLES);
	if (m_tenantCollectionModelCompPtr.IsValid()){
		BaseClass2::RegisterModel(m_tenantCollectionModelCompPtr.GetPtr(), MI_TENANTS);
	}
}


void CPartyRoleTemplateSyncComp::OnComponentDestroyed()
{
	BaseClass2::UnregisterAllModels();

	BaseClass::OnComponentDestroyed();
}


// reimplemented (imod::CMultiModelDispatcherBase)

void CPartyRoleTemplateSyncComp::OnModelChanged(int modelId, const istd::IChangeable::ChangeSet& changeSet)
{
	if (modelId == MI_ROLES){
		OnRolesChanged(changeSet);

		return;
	}

	const QByteArray tenantId = changeSet.GetChangeInfo(imtbase::IObjectCollection::CN_OBJECT_DATA_CHANGED).toByteArray();
	if (tenantId.isEmpty()){
		return;
	}

	imtbase::IOperationContext::OperationContextInfo owner;
	const QVariant operationContext = changeSet.GetChangeInfo(imtbase::IOperationContext::OPERATION_CONTEXT_INFO);
	if (operationContext.isValid()){
		owner = operationContext.value<imtbase::IOperationContext::OperationContextInfo>();
	}

	ApplyTenantChange(tenantId, owner.id, owner.name);
}


// private methods

void CPartyRoleTemplateSyncComp::OnRolesChanged(const istd::IChangeable::ChangeSet& changeSet)
{
	QByteArrayList changedRoleIds;
	bool isRemoved = false;
	if (changeSet.Contains(imtbase::IObjectCollection::CF_OBJECT_DATA_CHANGED)){
		changedRoleIds.append(changeSet.GetChangeInfo(imtbase::IObjectCollection::CN_OBJECT_DATA_CHANGED).toByteArray());
	}
	else if (changeSet.Contains(imtbase::ICollectionInfo::CF_REMOVED)){
		const QVariant changeInfo = changeSet.GetChangeInfo(imtbase::ICollectionInfo::CN_ELEMENTS_REMOVED);
		if (changeInfo.isValid()){
			changedRoleIds = changeInfo.value<imtbase::ICollectionInfo::MultiElementNotifierInfo>().elementIds;
		}

		isRemoved = true;
	}

	if (changedRoleIds.isEmpty()){
		return;
	}

	imtbase::IOperationContext::OperationContextInfo owner;
	const QVariant operationContext = changeSet.GetChangeInfo(imtbase::IOperationContext::OPERATION_CONTEXT_INFO);
	if (operationContext.isValid()){
		owner = operationContext.value<imtbase::IOperationContext::OperationContextInfo>();
	}

	for (const QByteArray& roleId : std::as_const(changedRoleIds)){
		if (!roleId.isEmpty()){
			ApplyRoleChange(roleId, isRemoved, owner.id, owner.name);
		}
	}
}


void CPartyRoleTemplateSyncComp::ApplyTenantChange(const QByteArray& tenantId, const QByteArray& userId, const QString& userName)
{
	bool isRead = false;
	const PartyRoleInfoList partyRoles = m_partyRoleCatalogCompPtr->GetRoles(tenantId, true, &isRead);
	if (!isRead){
		SendWarningMessage(0, QStringLiteral("The roles of the parties of '%1' could not be read: the templates do not follow the permissions of the organization")
					.arg(QString::fromUtf8(tenantId)), "CPartyRoleTemplateSyncComp");

		return;
	}

	for (const IPartyRoleInfoSharedPtr& partyRolePtr : partyRoles){
		if (!partyRolePtr->GetGrantedRoleIds().isEmpty()){
			ApplyTemplate(tenantId, *partyRolePtr, userId, userName, QStringLiteral("the permissions of the organization"));
		}
	}
}


void CPartyRoleTemplateSyncComp::ApplyTemplate(
			const QByteArray& tenantId,
			const IPartyRoleInfo& partyRole,
			const QByteArray& userId,
			const QString& userName,
			const QString& reason)
{
	ContractActor actor;
	actor.tenantId = tenantId;
	actor.userId = userId;
	actor.userName = userName;
	actor.productId = partyRole.GetTemplateProductId();

	QString error;
	ContractAllocationResults results;
	if (!m_contractManagerCompPtr->ApplyRoleTemplate(actor, partyRole.GetRoleId(), results, error)){
		SendWarningMessage(0, QStringLiteral("The permissions given by the role of the parties '%1' did not follow %2: %3")
					.arg(partyRole.GetName(), reason, error), "CPartyRoleTemplateSyncComp");

		return;
	}

	for (const ContractAllocationResult& result : std::as_const(results)){
		if (result.status == ContractAllocationResult::RS_FAILED){
			SendWarningMessage(0, QStringLiteral("The permissions given in the contract '%1' by the role of the parties '%2' stayed as they were: %3")
						.arg(QString::fromUtf8(result.contractId), partyRole.GetName(), result.errorMessage), "CPartyRoleTemplateSyncComp");
		}
	}
}

QByteArrayList CPartyRoleTemplateSyncComp::FindTenantIds(const QByteArray& roleId, bool isRemoved) const
{
	QByteArrayList retVal = m_bindingManagerCompPtr->GetTenantIds(*m_roleEntityTypeAttrPtr, roleId);
	if (!retVal.isEmpty() || !isRemoved){
		return retVal;
	}

	// The binding is deleted with the role: any organization may have given it
	return m_tenantManagerCompPtr->GetTenantIds();
}


QSet<QByteArray> CPartyRoleTemplateSyncComp::FindAffectedRoleIds(const QByteArray& tenantId, const QByteArray& roleId) const
{
	// The roles of the organization including others, read once
	QHash<QByteArray, QByteArrayList> includingRoleIds;
	for (const QByteArray& id : m_bindingManagerCompPtr->GetEntityIds(tenantId, *m_roleEntityTypeAttrPtr)){
		imtbase::IObjectCollection::DataPtr dataPtr;
		const IRole* rolePtr = m_roleCollectionCompPtr->GetObjectData(id, dataPtr) ? dynamic_cast<const IRole*>(dataPtr.GetPtr()) : nullptr;
		if (rolePtr == nullptr){
			continue;
		}

		for (const QByteArray& includedRoleId : rolePtr->GetIncludedRoles()){
			includingRoleIds[includedRoleId].append(id);
		}
	}

	// Walked with a visited set: a cycle of the included roles must not loop
	QSet<QByteArray> retVal = {roleId};
	QByteArrayList pendingRoleIds = {roleId};
	while (!pendingRoleIds.isEmpty()){
		const QByteArray pendingRoleId = pendingRoleIds.takeFirst();
		for (const QByteArray& includingRoleId : includingRoleIds.value(pendingRoleId)){
			if (!retVal.contains(includingRoleId)){
				retVal.insert(includingRoleId);
				pendingRoleIds.append(includingRoleId);
			}
		}
	}

	return retVal;
}


void CPartyRoleTemplateSyncComp::ApplyRoleChange(const QByteArray& roleId, bool isRemoved, const QByteArray& userId, const QString& userName)
{
	for (const QByteArray& tenantId : FindTenantIds(roleId, isRemoved)){
		bool isRead = false;
		const PartyRoleInfoList partyRoles = m_partyRoleCatalogCompPtr->GetRoles(tenantId, true, &isRead);
		if (!isRead){
			SendWarningMessage(0, QStringLiteral("The roles of the parties of '%1' could not be read: the templates giving the role '%2' do not follow it")
						.arg(QString::fromUtf8(tenantId), QString::fromUtf8(roleId)), "CPartyRoleTemplateSyncComp");

			continue;
		}

		// The own roles of the organization and the system roles with its template; most organizations have none
		PartyRoleInfoList templateRoles;
		for (const IPartyRoleInfoSharedPtr& partyRolePtr : partyRoles){
			if (!partyRolePtr->GetGrantedRoleIds().isEmpty()){
				templateRoles.append(partyRolePtr);
			}
		}

		if (templateRoles.isEmpty()){
			continue;
		}

		// A template gives the role also through a role including it; a removed role may be out of the roles including it already
		const QSet<QByteArray> affectedRoleIds = isRemoved ? QSet<QByteArray>() : FindAffectedRoleIds(tenantId, roleId);
		for (const IPartyRoleInfoSharedPtr& partyRolePtr : std::as_const(templateRoles)){
			QByteArrayList grantedRoleIds = partyRolePtr->GetGrantedRoleIds();
			bool isAffected = isRemoved;
			for (const QByteArray& grantedRoleId : std::as_const(grantedRoleIds)){
				isAffected = isAffected || affectedRoleIds.contains(grantedRoleId);
			}

			if (!isAffected){
				continue;
			}

			QString error;
			if (isRemoved && grantedRoleIds.contains(roleId)){
				grantedRoleIds.removeAll(roleId);
				if (!m_partyRoleCatalogCompPtr->SetRoleTemplate(
							tenantId,
							partyRolePtr->GetRoleId(),
							partyRolePtr->GetTemplateProductId(),
							grantedRoleIds,
							partyRolePtr->IsTemplateAutoGiven(),
							error)){
					SendWarningMessage(0, QStringLiteral("The removed role '%1' could not be taken out of the role of the parties '%2': %3")
								.arg(QString::fromUtf8(roleId), partyRolePtr->GetName(), error), "CPartyRoleTemplateSyncComp");
				}
			}

			ApplyTemplate(tenantId, *partyRolePtr, userId, userName, QStringLiteral("the role '%1'").arg(QString::fromUtf8(roleId)));
		}
	}
}


} // namespace imtauth


