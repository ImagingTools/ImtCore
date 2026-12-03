// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CPartyRoleTemplateSyncComp.h>


// ImtCore includes
#include <imtauth/ITenantMembership.h>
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

	m_roleCollectionModelCompPtr->AttachObserver(this);
}


void CPartyRoleTemplateSyncComp::OnComponentDestroyed()
{
	EnsureModelDetached();

	BaseClass::OnComponentDestroyed();
}


// reimplemented (imod::CSingleModelObserverBase)

void CPartyRoleTemplateSyncComp::OnUpdate(const istd::IChangeable::ChangeSet& changeSet)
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


// private methods

QByteArrayList CPartyRoleTemplateSyncComp::FindTenantIds(const QByteArray& roleId, const QByteArray& userId) const
{
	QByteArrayList retVal = m_bindingManagerCompPtr->GetTenantIds(*m_roleEntityTypeAttrPtr, roleId);
	if (!retVal.isEmpty() || userId.isEmpty()){
		return retVal;
	}

	retVal = m_tenantManagerCompPtr->GetOwnedOrCreatedTenantIds(userId);
	if (!m_membershipManagerCompPtr.IsValid()){
		return retVal;
	}

	for (const QByteArray& membershipId : m_membershipManagerCompPtr->GetMembershipsByUser(userId)){
		ITenantMembershipUniquePtr membershipPtr = m_membershipManagerCompPtr->GetMembership(membershipId);
		if (membershipPtr.IsValid() && !retVal.contains(membershipPtr->GetTenantId())){
			retVal.append(membershipPtr->GetTenantId());
		}
	}

	return retVal;
}


void CPartyRoleTemplateSyncComp::ApplyRoleChange(const QByteArray& roleId, bool isRemoved, const QByteArray& userId, const QString& userName)
{
	for (const QByteArray& tenantId : FindTenantIds(roleId, userId)){
		bool isRead = false;
		const PartyRoleInfoList partyRoles = m_partyRoleCatalogCompPtr->GetRoles(tenantId, true, &isRead);
		if (!isRead){
			SendWarningMessage(0, QStringLiteral("The roles of the parties of '%1' could not be read: the templates giving the role '%2' do not follow it")
						.arg(QString::fromUtf8(tenantId), QString::fromUtf8(roleId)), "CPartyRoleTemplateSyncComp");

			continue;
		}

		for (const IPartyRoleInfoSharedPtr& partyRolePtr : partyRoles){
			QByteArrayList grantedRoleIds = partyRolePtr->GetGrantedRoleIds();
			if (partyRolePtr->GetOwnerTenantId() != tenantId || !grantedRoleIds.contains(roleId)){
				continue;
			}

			QString error;
			if (isRemoved){
				grantedRoleIds.removeAll(roleId);

				IPartyRoleInfoUniquePtr changedPtr = m_partyRoleCatalogCompPtr->GetRole(partyRolePtr->GetRoleId());
				if (!changedPtr.IsValid()){
					continue;
				}

				changedPtr->SetGrantedRoleIds(grantedRoleIds);
				if (!m_partyRoleCatalogCompPtr->UpdateRole(*changedPtr, error)){
					SendWarningMessage(0, QStringLiteral("The removed role '%1' could not be taken out of the role of the parties '%2': %3")
								.arg(QString::fromUtf8(roleId), partyRolePtr->GetName(), error), "CPartyRoleTemplateSyncComp");
				}
			}

			ContractActor actor;
			actor.tenantId = tenantId;
			actor.userId = userId;
			actor.userName = userName;
			actor.productId = partyRolePtr->GetTemplateProductId();

			ContractAllocationResults results;
			if (!m_contractManagerCompPtr->ApplyRoleTemplate(actor, partyRolePtr->GetRoleId(), results, error)){
				SendWarningMessage(0, QStringLiteral("The permissions given by the role of the parties '%1' did not follow the role '%2': %3")
							.arg(partyRolePtr->GetName(), QString::fromUtf8(roleId), error), "CPartyRoleTemplateSyncComp");

				continue;
			}

			for (const ContractAllocationResult& result : std::as_const(results)){
				if (result.status == ContractAllocationResult::RS_FAILED){
					SendWarningMessage(0, QStringLiteral("The permissions given in the contract '%1' by the role of the parties '%2' stayed as they were: %3")
								.arg(QString::fromUtf8(result.contractId), partyRolePtr->GetName(), result.errorMessage), "CPartyRoleTemplateSyncComp");
				}
			}
		}
	}
}


} // namespace imtauth


