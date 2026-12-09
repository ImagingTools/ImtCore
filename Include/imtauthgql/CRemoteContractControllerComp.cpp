// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CRemoteContractControllerComp.h>


// ImtCore includes
#include <imtauth/IDocumentShareInfo.h>
#include <imtsdl/imtsdl.h>
#include <imtsdl/TElementList.h>
#include <imtgql/CGqlRequest.h>
#include <imtgql/CGqlRequestContextManager.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Contracts.h>


namespace imtauthgql
{


// public methods

// reimplemented (imtauth::ITenantRelationshipProvider)

imtauth::RelatedTenantInfos CRemoteContractControllerComp::GetRelatedTenants(const QByteArray& tenantId, const QByteArray& productId, QString* tenantNamePtr, bool* isReadPtr) const
{
	namespace sdlauth = sdl::V1_0::imtauth;

	imtauth::RelatedTenantInfos retVal;
	if (isReadPtr != nullptr){
		*isReadPtr = false;
	}

	if (tenantId.isEmpty()){
		return retVal;
	}

	sdlauth::GetRelatedTenantsRequestArguments arguments;
	arguments.input.emplace();
	arguments.input->tenantId = tenantId;

	imtgql::CGqlRequest gqlRequest;
	if (!sdlauth::CGetRelatedTenantsGqlRequest::SetupGqlRequest(gqlRequest, arguments)){
		return retVal;
	}

	// The authorization server answers for the product the request goes with
	const imtgql::IGqlContext* contextPtr = imtgql::CGqlRequestContextManager::GetContext();
	const QByteArray contextProductId = (contextPtr != nullptr) ? contextPtr->GetProductId() : QByteArray();
	if (productId.isEmpty() || (!contextProductId.isEmpty() && contextProductId != productId)){
		return retVal;
	}

	QString errorMessage;
	const sdlauth::CGetRelatedTenantsPayload payload = SendModelRequest<sdlauth::CGetRelatedTenantsPayload>(gqlRequest, errorMessage);
	if (!errorMessage.isEmpty() || !payload.relatedTenants || !payload.errorMessage.value_or(QString()).isEmpty()){
		return retVal;
	}

	if (tenantNamePtr != nullptr){
		*tenantNamePtr = payload.tenantName.value_or(QString());
	}

	for (const istd::TNullableValue<sdlauth::CRelatedTenant>& item : *payload.relatedTenants){
		if (!item){
			continue;
		}

		imtauth::RelatedTenantInfo relatedTenant;
		relatedTenant.tenantId = item->tenantId.value_or(QByteArray());
		relatedTenant.tenantName = item->tenantName.value_or(QString());
		relatedTenant.isEffective = item->isEffective.value_or(false);
		relatedTenant.relatedContractIds = imtsdl::FromElementList(item->relatedContractIds);
		relatedTenant.sharingContractIds = imtsdl::FromElementList(item->sharingContractIds);
		if (item->sharingContracts){
			for (const istd::TNullableValue<sdlauth::CContractTitle>& titleItem : *item->sharingContracts){
				if (!titleItem || titleItem->contractId.value_or(QByteArray()).isEmpty()){
					continue;
				}

				imtauth::ContractTitle title;
				title.contractId = titleItem->contractId.value_or(QByteArray());
				title.number = titleItem->number.value_or(QString());
				title.name = titleItem->name.value_or(QString());
				relatedTenant.sharingContracts.append(title);
			}
		}
		if (item->sharingDistributions){
			for (const istd::TNullableValue<sdlauth::CContractShareDistribution>& distributionItem : *item->sharingDistributions){
				const int distributionMode = distributionItem ? imtauth::DistributionModeFromString(distributionItem->distributionMode.value_or(QString())) : -1;
				if (distributionMode < 0 || distributionMode == imtauth::IDocumentShareInfo::DDM_CONTRACT_DEFAULT){
					continue;
				}

				imtauth::ContractShareDistribution distribution;
				distribution.contractId = distributionItem->contractId.value_or(QByteArray());
				distribution.distributionMode = distributionMode;
				distribution.groupIds = imtsdl::FromElementList(distributionItem->groupIds);
				relatedTenant.sharingDistributions.append(distribution);
			}
		}
		relatedTenant.relatedSince = imtsdl::FromSdlTime(item->relatedSince);
		if (!relatedTenant.tenantId.isEmpty()){
			retVal.append(relatedTenant);
		}
	}

	if (isReadPtr != nullptr){
		*isReadPtr = true;
	}

	return retVal;
}


// reimplemented (imtauth::IContractSummaryProvider)

bool CRemoteContractControllerComp::GetContractSummary(const QByteArray& contractId, imtauth::ContractSummary& summary) const
{
	namespace sdlauth = sdl::V1_0::imtauth;

	static const qint64 s_cacheLifetimeMs = 10000;

	const imtgql::IGqlContext* contextPtr = imtgql::CGqlRequestContextManager::GetContext();
	const QByteArray tenantId = (contextPtr != nullptr) ? contextPtr->GetTenantId() : QByteArray();
	if (contractId.isEmpty() || tenantId.isEmpty()){
		return false;
	}

	const QByteArray cacheKey = tenantId + '/' + contractId;
	const qint64 now = QDateTime::currentMSecsSinceEpoch();
	{
		QMutexLocker locker(&m_summaryCacheMutex);
		const auto cachedIter = m_summaryCache.constFind(cacheKey);
		if (cachedIter != m_summaryCache.constEnd() && (now - cachedIter->readAt) < s_cacheLifetimeMs){
			summary = cachedIter->summary;

			return cachedIter->isKnown;
		}
	}

	sdlauth::GetContractRequestArguments arguments;
	arguments.input.emplace();
	arguments.input->tenantId = tenantId;
	arguments.input->contractId = contractId;

	imtgql::CGqlRequest gqlRequest;
	if (!sdlauth::CGetContractGqlRequest::SetupGqlRequest(gqlRequest, arguments)){
		return false;
	}

	QString errorMessage;
	const sdlauth::CGetContractPayload payload = SendModelRequest<sdlauth::CGetContractPayload>(gqlRequest, errorMessage);
	if (!errorMessage.isEmpty()){
		// Not read: the next request asks again
		return false;
	}

	CachedSummary cached;
	cached.readAt = now;
	if (payload.contract && payload.errorMessage.value_or(QString()).isEmpty()){
		const sdlauth::CContract& contract = *payload.contract;

		cached.isKnown = true;
		cached.summary.contractId = contract.id.value_or(contractId);
		cached.summary.number = contract.number.value_or(QString());
		cached.summary.name = contract.name.value_or(QString());
		cached.summary.typeName = contract.typeName.value_or(QString());
		cached.summary.state = contract.state
					? imtsdl::ConvertEnum<imtauth::ContractState>(*contract.state)
					: imtauth::CS_DRAFT;

		if (contract.parties){
			for (const istd::TNullableValue<sdlauth::CContractParty>& partyItem : *contract.parties){
				if (!partyItem || partyItem->tenantId.value_or(QByteArray()).isEmpty()){
					continue;
				}

				imtauth::IContractInfo::Party party;
				party.tenantId = *partyItem->tenantId;
				party.tenantName = partyItem->tenantName.value_or(QString());
				party.roleId = partyItem->roleId.value_or(QByteArray());
				party.roleName = partyItem->roleName.value_or(QString());
				if (partyItem->state){
					party.state = imtsdl::ConvertEnum<imtauth::IContractInfo::PartyState>(*partyItem->state);
				}
				cached.summary.parties.append(party);
			}
		}
	}

	{
		QMutexLocker locker(&m_summaryCacheMutex);
		m_summaryCache.insert(cacheKey, cached);
	}

	summary = cached.summary;

	return cached.isKnown;
}


// protected methods

// reimplemented (sdl::V1_0::imtauth::CContractsGqlHandlerCompBase)

sdl::V1_0::imtauth::CGetContractsPayload CRemoteContractControllerComp::OnGetContracts(
			const sdl::V1_0::imtauth::CGetContractsGqlRequest& /*getContractsRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CGetContractsPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CGetContractPayload CRemoteContractControllerComp::OnGetContract(
			const sdl::V1_0::imtauth::CGetContractGqlRequest& /*getContractRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CGetContractPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CGetContractEventsPayload CRemoteContractControllerComp::OnGetContractEvents(
			const sdl::V1_0::imtauth::CGetContractEventsGqlRequest& /*getContractEventsRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CGetContractEventsPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CGetContractAttachmentPayload CRemoteContractControllerComp::OnGetContractAttachment(
			const sdl::V1_0::imtauth::CGetContractAttachmentGqlRequest& /*getContractAttachmentRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CGetContractAttachmentPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CGetRelatedTenantsPayload CRemoteContractControllerComp::OnGetRelatedTenants(
			const sdl::V1_0::imtauth::CGetRelatedTenantsGqlRequest& /*getRelatedTenantsRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CGetRelatedTenantsPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CGetContractPartyCandidatesPayload CRemoteContractControllerComp::OnGetContractPartyCandidates(
			const sdl::V1_0::imtauth::CGetContractPartyCandidatesGqlRequest& /*getContractPartyCandidatesRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CGetContractPartyCandidatesPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CGetContractAllocationTargetsPayload CRemoteContractControllerComp::OnGetContractAllocationTargets(
			const sdl::V1_0::imtauth::CGetContractAllocationTargetsGqlRequest& /*getContractAllocationTargetsRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CGetContractAllocationTargetsPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CGiveContractPermissionsToManyPayload CRemoteContractControllerComp::OnGiveContractPermissionsToMany(
			const sdl::V1_0::imtauth::CGiveContractPermissionsToManyGqlRequest& /*giveContractPermissionsToManyRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CGiveContractPermissionsToManyPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CContractCommandPayload CRemoteContractControllerComp::OnCreateContract(
			const sdl::V1_0::imtauth::CCreateContractGqlRequest& /*createContractRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CContractCommandPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CContractCommandPayload CRemoteContractControllerComp::OnUpdateContract(
			const sdl::V1_0::imtauth::CUpdateContractGqlRequest& /*updateContractRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CContractCommandPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CContractCommandPayload CRemoteContractControllerComp::OnAddContractPartyByCode(
			const sdl::V1_0::imtauth::CAddContractPartyByCodeGqlRequest& /*addContractPartyByCodeRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CContractCommandPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CContractCommandPayload CRemoteContractControllerComp::OnRemoveContract(
			const sdl::V1_0::imtauth::CRemoveContractGqlRequest& /*removeContractRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CContractCommandPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CContractCommandPayload CRemoteContractControllerComp::OnSubmitContract(
			const sdl::V1_0::imtauth::CSubmitContractGqlRequest& /*submitContractRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CContractCommandPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CContractCommandPayload CRemoteContractControllerComp::OnCancelContract(
			const sdl::V1_0::imtauth::CCancelContractGqlRequest& /*cancelContractRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CContractCommandPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CContractCommandPayload CRemoteContractControllerComp::OnRequestContractChanges(
			const sdl::V1_0::imtauth::CRequestContractChangesGqlRequest& /*requestContractChangesRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CContractCommandPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CContractCommandPayload CRemoteContractControllerComp::OnApproveContract(
			const sdl::V1_0::imtauth::CApproveContractGqlRequest& /*approveContractRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CContractCommandPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CContractCommandPayload CRemoteContractControllerComp::OnSignContract(
			const sdl::V1_0::imtauth::CSignContractGqlRequest& /*signContractRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CContractCommandPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CContractCommandPayload CRemoteContractControllerComp::OnDeclineContract(
			const sdl::V1_0::imtauth::CDeclineContractGqlRequest& /*declineContractRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CContractCommandPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CContractCommandPayload CRemoteContractControllerComp::OnGiveContractNotice(
			const sdl::V1_0::imtauth::CGiveContractNoticeGqlRequest& /*giveContractNoticeRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CContractCommandPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CContractCommandPayload CRemoteContractControllerComp::OnRevokeContractNotice(
			const sdl::V1_0::imtauth::CRevokeContractNoticeGqlRequest& /*revokeContractNoticeRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CContractCommandPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CContractCommandPayload CRemoteContractControllerComp::OnGiveContractNonRenewalNotice(
			const sdl::V1_0::imtauth::CGiveContractNonRenewalNoticeGqlRequest& /*giveContractNonRenewalNoticeRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CContractCommandPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CContractCommandPayload CRemoteContractControllerComp::OnGiveContractPermissions(
			const sdl::V1_0::imtauth::CGiveContractPermissionsGqlRequest& /*giveContractPermissionsRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CContractCommandPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CContractCommandPayload CRemoteContractControllerComp::OnWithdrawContractPermissions(
			const sdl::V1_0::imtauth::CWithdrawContractPermissionsGqlRequest& /*withdrawContractPermissionsRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CContractCommandPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CContractCommandPayload CRemoteContractControllerComp::OnAddContractAttachment(
			const sdl::V1_0::imtauth::CAddContractAttachmentGqlRequest& /*addContractAttachmentRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CContractCommandPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CContractCommandPayload CRemoteContractControllerComp::OnSetContractPrivateInfo(
			const sdl::V1_0::imtauth::CSetContractPrivateInfoGqlRequest& /*setContractPrivateInfoRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CContractCommandPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CContractCommandPayload CRemoteContractControllerComp::OnSetContractAllocationGroups(
			const sdl::V1_0::imtauth::CSetContractAllocationGroupsGqlRequest& /*setContractAllocationGroupsRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CContractCommandPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CContractCommandPayload CRemoteContractControllerComp::OnAddContractDocumentEvents(
			const sdl::V1_0::imtauth::CAddContractDocumentEventsGqlRequest& /*addContractDocumentEventsRequest*/,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& errorMessage) const
{
	// The events come from the server itself (IContractDocumentJournal), never from a client through it
	errorMessage = QStringLiteral("The events of the documents come from the server of a product only");

	return sdl::V1_0::imtauth::CContractCommandPayload();
}


sdl::V1_0::imtauth::CContractCommandPayload CRemoteContractControllerComp::OnSetContractDocumentDistribution(
			const sdl::V1_0::imtauth::CSetContractDocumentDistributionGqlRequest& /*setContractDocumentDistributionRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CContractCommandPayload>(gqlRequest, errorMessage);
}


} // namespace imtauthgql


