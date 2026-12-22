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


/**
	A contract with people of the organization that binds its list now, in the product.
*/
bool IsAudienceContractInForce(const IContractInfo& contract, const QByteArray& tenantId, const QByteArray& productId, const QDateTime& now)
{
	const int audienceIndex = FindAudienceParty(contract);

	return audienceIndex >= 0
				&& contract.GetProductId() == productId
				&& contract.GetInitiatorTenantId() == tenantId
				&& IsContractInForce(contract, now)
				&& IsPartyBoundAt(contract, contract.GetParties()[audienceIndex], now);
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


AudienceSharingContracts CContractRelationshipProviderComp::GetAudienceSharingContracts(const QByteArray& tenantId, const QByteArray& productId, bool* isReadPtr) const
{
	AudienceSharingContracts retVal;
	if (isReadPtr != nullptr){
		*isReadPtr = false;
	}

	if (tenantId.isEmpty() || productId.isEmpty()){
		return retVal;
	}

	// Without the lists nobody gives anything: an empty answer, not an error
	if (!m_contractAudienceCompPtr.IsValid()){
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}

		return retVal;
	}

	// Only the contracts with a list, by the index: an organization may have tens of thousands of others
	bool isRead = false;
	const ContractInfoList contracts = m_contractProviderCompPtr->GetAudienceContracts(tenantId, productId, &isRead);
	const QDateTime now = QDateTime::currentDateTimeUtc();
	QByteArrayList contractIds;
	for (const IContractInfoSharedPtr& contractPtr : contracts){
		if (!contractPtr.IsValid() || !IsAudienceContractInForce(*contractPtr, tenantId, productId, now)){
			continue;
		}

		AudienceSharingContract item;
		item.title.contractId = contractPtr->GetContractId();
		item.title.number = contractPtr->GetNumber();
		item.title.name = contractPtr->GetName();
		item.isAcceptanceRequired = contractPtr->IsPersonalAcceptanceRequired();

		QList<ContractShareDistribution> distributions;
		isRead = AppendSharingDistributions(distributions, *contractPtr, tenantId, {item.title.contractId}) && isRead;
		if (!distributions.isEmpty()){
			item.distribution = distributions.first();
		}

		contractIds.append(item.title.contractId);
		retVal.append(item);
	}

	QHash<QByteArray, qint64> revisions;
	if (!contractIds.isEmpty()){
		isRead = m_contractAudienceCompPtr->GetAudienceRevisions(contractIds, revisions) && isRead;
	}

	for (AudienceSharingContract& item : retVal){
		item.audienceRevision = revisions.value(item.title.contractId);
	}

	if (isReadPtr != nullptr){
		*isReadPtr = isRead;
	}

	return retVal;
}


RelatedTenantInfos CContractRelationshipProviderComp::GetPersonalShareTargets(
			const QByteArray& userId,
			const QByteArray& productId,
			const QByteArray& contractId,
			bool* isReadPtr) const
{
	RelatedTenantInfos retVal;
	if (isReadPtr != nullptr){
		*isReadPtr = false;
	}

	if (userId.isEmpty() || productId.isEmpty()){
		return retVal;
	}

	if (!m_contractAudienceCompPtr.IsValid()){
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}

		return retVal;
	}

	// Only the contracts addressing the user, found by the index of its ID
	UserAudienceEntries entries;
	if (!m_contractAudienceCompPtr->GetUserAudiences(userId, entries)){
		return retVal;
	}

	bool isRead = true;
	const QDateTime now = QDateTime::currentDateTimeUtc();
	QMap<QByteArray, RelatedTenantInfo> targets;
	for (const UserAudienceEntry& entry : std::as_const(entries)){
		if (!contractId.isEmpty() && entry.contractId != contractId){
			continue;
		}

		IContractInfoUniquePtr contractPtr = m_contractProviderCompPtr->GetContract(entry.contractId);
		if (!contractPtr.IsValid()){
			isRead = false;

			continue;
		}

		const QByteArray tenantId = contractPtr->GetInitiatorTenantId();
		if (!IsAudienceContractInForce(*contractPtr, tenantId, productId, now)){
			continue;
		}

		// Bound by the contract: accepted it, or need not answer and did not refuse
		ContractMemberAnswer answer = CMA_PENDING;
		if (!ReadMemberAnswer(*m_contractProviderCompPtr, entry.contractId, userId, answer)){
			isRead = false;

			continue;
		}

		const bool isAcceptanceRequired = entry.acceptanceRequired < 0 ? contractPtr->IsPersonalAcceptanceRequired() : entry.acceptanceRequired > 0;
		if (answer == CMA_DECLINED || (isAcceptanceRequired && answer != CMA_ACCEPTED)){
			continue;
		}

		RelatedTenantInfo& target = targets[tenantId];
		target.tenantId = tenantId;
		target.isEffective = true;
		target.relatedContractIds.append(entry.contractId);
		target.sharingContractIds.append(entry.contractId);
		AppendContractTitle(target.sharingContracts, *contractPtr);
	}

	for (RelatedTenantInfo& target : targets){
		if (m_tenantManagerCompPtr.IsValid()){
			ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(target.tenantId);
			if (tenantPtr.IsValid()){
				target.tenantName = tenantPtr->GetTenantName();
			}
		}

		retVal.append(target);
	}

	if (isReadPtr != nullptr){
		*isReadPtr = isRead;
	}

	return retVal;
}


bool CContractRelationshipProviderComp::FilterBoundAudience(
			const QByteArray& tenantId,
			const QByteArray& productId,
			const QByteArray& contractId,
			const QByteArrayList& userIds,
			QByteArrayList& boundUserIds) const
{
	// The result may be the list asked about
	const QByteArrayList askedIds = userIds;
	boundUserIds.clear();
	if (tenantId.isEmpty() || productId.isEmpty() || contractId.isEmpty() || !m_contractAudienceCompPtr.IsValid()){
		return false;
	}

	IContractInfoUniquePtr contractPtr = m_contractProviderCompPtr->GetContract(contractId);
	if (!contractPtr.IsValid()){
		return false;
	}

	// A contract of another organization or product, or no longer in force, binds nobody
	if (!IsAudienceContractInForce(*contractPtr, tenantId, productId, QDateTime::currentDateTimeUtc())){
		return true;
	}

	return m_contractAudienceCompPtr->FilterBoundAudience(contractId, contractPtr->IsPersonalAcceptanceRequired(), askedIds, boundUserIds);
}


} // namespace imtauth


