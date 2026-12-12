// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CContractRelationshipProviderComp.h>


// Qt includes
#include <QtCore/QHash>
#include <QtCore/QMap>

// ImtCore includes
#include <imtauth/ContractState.h>


namespace imtauth
{


namespace
{


/**
	Add the contract to the ones documents can be shared under now, once.
*/
void AppendContractTitle(QList<ContractTitle>& titles, const IContractInfo& contract)
{
	for (const ContractTitle& title : titles){
		if (title.contractId == contract.GetContractId()){
			return;
		}
	}

	ContractTitle title;
	title.contractId = contract.GetContractId();
	title.number = contract.GetNumber();
	title.name = contract.GetName();
	titles.append(title);
}


/**
	Add the contract and the ones it replaced: the documents shared under a replaced contract stay shared under the new one.
*/
QByteArrayList AppendSharingContract(QByteArrayList& contractIds, const QByteArray& contractId, const QHash<QByteArray, IContractInfoSharedPtr>& contractsById)
{
	QByteArrayList appendedIds;
	QByteArrayList pendingIds = {contractId};
	while (!pendingIds.isEmpty()){
		const QByteArray currentId = pendingIds.takeFirst();
		if (currentId.isEmpty() || contractIds.contains(currentId)){
			continue;
		}

		contractIds.append(currentId);
		appendedIds.append(currentId);

		const IContractInfoSharedPtr contractPtr = contractsById.value(currentId);
		if (!contractPtr.IsValid()){
			continue;
		}

		for (const IContractInfo::Reference& reference : contractPtr->GetReferences()){
			if (reference.type == IContractInfo::RT_SUPERSEDES){
				pendingIds.append(reference.contractId);
			}
		}
	}

	return appendedIds;
}


} // anonymous namespace


// private methods

bool CContractRelationshipProviderComp::AppendSharingDistributions(
			QList<ContractShareDistribution>& distributions,
			const IContractInfo& contract,
			const QByteArray& tenantId,
			const QByteArrayList& contractIds) const
{
	if (contractIds.isEmpty()){
		return true;
	}

	// Only the decision of the asking organization: its private records of the contract in force.
	// A record that could not be read is no "nothing decided": the product default could show documents the organization restricted
	const IContractPartyPrivateInfoUniquePtr privateInfoPtr = m_contractProviderCompPtr->GetPrivateInfo(contract.GetContractId(), tenantId);
	if (!privateInfoPtr.IsValid()){
		return false;
	}

	if (privateInfoPtr->GetDocumentDistributionMode() < 0){
		return true;
	}

	for (const QByteArray& contractId : contractIds){
		ContractShareDistribution distribution;
		distribution.contractId = contractId;
		distribution.distributionMode = privateInfoPtr->GetDocumentDistributionMode();
		distribution.groupIds = privateInfoPtr->GetDocumentGroupIds();
		distributions.append(distribution);
	}

	return true;
}


// reimplemented (imtauth::ITenantRelationshipProvider)

RelatedTenantInfos CContractRelationshipProviderComp::GetRelatedTenants(const QByteArray& tenantId, const QByteArray& productId, QString* tenantNamePtr, bool* isReadPtr) const
{
	if (productId.isEmpty()){
		if (isReadPtr != nullptr){
			*isReadPtr = false;
		}
		return RelatedTenantInfos();
	}

	struct PartnerLinks
	{
		RelatedTenantInfo info;
		QList<RelationshipPeriod> periods;
		bool isRelated = false;
	};

	bool isRead = false;
	const ContractInfoList contracts = m_contractProviderCompPtr->GetContractsOfParty(tenantId, productId, &isRead);
	if (isReadPtr != nullptr){
		*isReadPtr = isRead;
	}

	QHash<QByteArray, IContractInfoSharedPtr> contractsById;
	for (const IContractInfoSharedPtr& contractPtr : contracts){
		if (contractPtr.IsValid()){
			contractsById.insert(contractPtr->GetContractId(), contractPtr);
		}
	}

	const QDateTime now = QDateTime::currentDateTimeUtc();
	QMap<QByteArray, PartnerLinks> partners;
	for (const IContractInfoSharedPtr& contractPtr : contracts){
		// The groups of an internal contract are no partners
		if (!contractPtr.IsValid() || contractPtr->GetProductId() != productId || IsInternalContract(*contractPtr)){
			continue;
		}

		const IContractInfo::Parties parties = contractPtr->GetParties();
		for (const IContractInfo::Link& link : contractPtr->GetLinks()){
			if (link.tenantAId != tenantId && link.tenantBId != tenantId){
				continue;
			}

			RelationshipPeriod period;
			if (!GetLinkPeriod(*contractPtr, link, now, period)){
				continue;
			}

			const QByteArray partnerId = (link.tenantAId == tenantId) ? link.tenantBId : link.tenantAId;
			PartnerLinks& partner = partners[partnerId];
			if (partner.info.tenantId.isEmpty()){
				partner.info.tenantId = partnerId;
				partner.info.isEffective = false;
				const int partyIndex = FindContractParty(parties, partnerId);
				partner.info.tenantName = (partyIndex >= 0) ? parties[partyIndex].tenantName : QString();
			}

			partner.periods.append(period);
			if (!period.end.isValid()){
				partner.isRelated = true;
				partner.info.relatedContractIds.append(contractPtr->GetContractId());
			}

			if (IsLinkInForce(*contractPtr, link, now)){
				partner.info.isEffective = true;
				if (link.isSharingAllowed){
					AppendContractTitle(partner.info.sharingContracts, *contractPtr);
					const QByteArrayList appendedIds = AppendSharingContract(partner.info.sharingContractIds, contractPtr->GetContractId(), contractsById);
					if (!AppendSharingDistributions(partner.info.sharingDistributions, *contractPtr, tenantId, appendedIds) && isReadPtr != nullptr){
						*isReadPtr = false;
					}
				}
			}
		}
	}

	if (tenantNamePtr != nullptr && m_tenantManagerCompPtr.IsValid()){
		ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(tenantId);
		if (tenantPtr.IsValid()){
			*tenantNamePtr = tenantPtr->GetTenantName();
		}
	}

	RelatedTenantInfos retVal;
	for (PartnerLinks& partner : partners){
		if (!partner.isRelated){
			continue;
		}

		if (m_tenantManagerCompPtr.IsValid()){
			ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(partner.info.tenantId);
			if (tenantPtr.IsValid()){
				partner.info.tenantName = tenantPtr->GetTenantName();
			}
		}

		partner.info.relatedSince = GetUninterruptedStart(partner.periods);
		retVal.append(partner.info);
	}

	return retVal;
}


} // namespace imtauth


