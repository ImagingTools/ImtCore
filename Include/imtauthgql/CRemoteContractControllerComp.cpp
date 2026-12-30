// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CRemoteContractControllerComp.h>


// ImtCore includes
#include <imtauth/IDocumentShareInfo.h>
#include <imtsdl/imtsdl.h>
#include <imtsdl/TElementList.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Contracts.h>


namespace imtauthgql
{


namespace
{


namespace sdlauth = sdl::V1_0::imtauth;


imtauth::RelatedTenantInfo ReadRelatedTenant(const sdlauth::CRelatedTenant& item)
{
	imtauth::RelatedTenantInfo retVal;
	retVal.tenantId = item.tenantId.value_or(QByteArray());
	retVal.tenantName = item.tenantName.value_or(QString());
	retVal.isKnown = item.isKnown.value_or(true);
	retVal.isEffective = item.isEffective.value_or(false);
	retVal.relatedContractIds = imtsdl::FromElementList(item.relatedContractIds);
	retVal.sharingContractIds = imtsdl::FromElementList(item.sharingContractIds);
	if (item.sharingContracts){
		for (const istd::TNullableValue<sdlauth::CContractTitle>& titleItem : *item.sharingContracts){
			if (!titleItem || titleItem->contractId.value_or(QByteArray()).isEmpty()){
				continue;
			}

			imtauth::ContractTitle title;
			title.contractId = titleItem->contractId.value_or(QByteArray());
			title.number = titleItem->number.value_or(QString());
			title.name = titleItem->name.value_or(QString());
			retVal.sharingContracts.append(title);
		}
	}
	if (item.sharingDistributions){
		for (const istd::TNullableValue<sdlauth::CContractShareDistribution>& distributionItem : *item.sharingDistributions){
			const int distributionMode = distributionItem ? imtauth::DistributionModeFromString(distributionItem->distributionMode.value_or(QString())) : -1;
			if (distributionMode < 0 || distributionMode == imtauth::IDocumentShareInfo::DDM_CONTRACT_DEFAULT){
				continue;
			}

			imtauth::ContractShareDistribution distribution;
			distribution.contractId = distributionItem->contractId.value_or(QByteArray());
			distribution.distributionMode = distributionMode;
			distribution.groupIds = imtsdl::FromElementList(distributionItem->groupIds);
			retVal.sharingDistributions.append(distribution);
		}
	}
	retVal.relatedSince = imtsdl::FromSdlTime(item.relatedSince);

	return retVal;
}


/**
	The authorization server answers for the product the request goes with: a request for another product is not sent.
*/
bool IsRequestProduct(const QByteArray& productId)
{
	const imtgql::IGqlContext* contextPtr = imtgql::CGqlRequestContextManager::GetContext();
	const QByteArray contextProductId = (contextPtr != nullptr) ? contextPtr->GetProductId() : QByteArray();

	return !productId.isEmpty() && (contextProductId.isEmpty() || contextProductId == productId);
}


} // anonymous namespace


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
	if (!IsRequestProduct(productId) || !SetServerContext(productId, gqlRequest)){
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

		const imtauth::RelatedTenantInfo relatedTenant = ReadRelatedTenant(*item);
		if (!relatedTenant.tenantId.isEmpty()){
			retVal.append(relatedTenant);
		}
	}

	if (isReadPtr != nullptr){
		*isReadPtr = true;
	}

	return retVal;
}


imtauth::AudienceSharingContracts CRemoteContractControllerComp::GetAudienceSharingContracts(const QByteArray& tenantId, const QByteArray& productId, bool* isReadPtr) const
{
	imtauth::AudienceSharingContracts retVal;
	if (isReadPtr != nullptr){
		*isReadPtr = false;
	}

	if (tenantId.isEmpty() || !IsRequestProduct(productId)){
		return retVal;
	}

	sdlauth::GetAudienceSharingContractsRequestArguments arguments;
	arguments.input.emplace();
	arguments.input->tenantId = tenantId;

	imtgql::CGqlRequest gqlRequest;
	if (!sdlauth::CGetAudienceSharingContractsGqlRequest::SetupGqlRequest(gqlRequest, arguments)){
		return retVal;
	}

	QString errorMessage;
	const sdlauth::CGetAudienceSharingContractsPayload payload = SendModelRequest<sdlauth::CGetAudienceSharingContractsPayload>(gqlRequest, errorMessage);
	if (!errorMessage.isEmpty() || !payload.contracts || !payload.errorMessage.value_or(QString()).isEmpty()){
		return retVal;
	}

	for (const istd::TNullableValue<sdlauth::CAudienceSharingContract>& item : *payload.contracts){
		if (!item || item->contractId.value_or(QByteArray()).isEmpty()){
			continue;
		}

		imtauth::AudienceSharingContract contract;
		contract.title.contractId = item->contractId.value_or(QByteArray());
		contract.title.number = item->number.value_or(QString());
		contract.title.name = item->name.value_or(QString());
		contract.isAcceptanceRequired = item->isAcceptanceRequired.value_or(false);
		contract.audienceRevision = item->audienceRevision.value_or(0);
		if (item->distribution){
			const int distributionMode = imtauth::DistributionModeFromString(item->distribution->distributionMode.value_or(QString()));
			if (distributionMode >= 0 && distributionMode != imtauth::IDocumentShareInfo::DDM_CONTRACT_DEFAULT){
				contract.distribution.contractId = contract.title.contractId;
				contract.distribution.distributionMode = distributionMode;
				contract.distribution.groupIds = imtsdl::FromElementList(item->distribution->groupIds);
			}
		}

		retVal.append(contract);
	}

	if (isReadPtr != nullptr){
		*isReadPtr = true;
	}

	return retVal;
}


imtauth::RelatedTenantInfos CRemoteContractControllerComp::GetPersonalShareTargets(
			const QByteArray& userId,
			const QByteArray& productId,
			const QByteArray& contractId,
			bool* isReadPtr) const
{
	imtauth::RelatedTenantInfos retVal;
	if (isReadPtr != nullptr){
		*isReadPtr = false;
	}

	// The authorization server answers only for the user of the request, or for the user this server names when there is no caller
	const imtgql::IGqlContext* contextPtr = imtgql::CGqlRequestContextManager::GetContext();
	if (userId.isEmpty() || (contextPtr != nullptr && contextPtr->GetUserId() != userId) || !IsRequestProduct(productId)){
		return retVal;
	}

	sdlauth::GetPersonalShareTargetsRequestArguments arguments;
	arguments.input.emplace();
	if (!contractId.isEmpty()){
		arguments.input->contractId = contractId;
	}

	if (contextPtr == nullptr){
		arguments.input->userId = userId;
	}

	imtgql::CGqlRequest gqlRequest;
	if (		!sdlauth::CGetPersonalShareTargetsGqlRequest::SetupGqlRequest(gqlRequest, arguments) ||
				!SetServerContext(productId, gqlRequest)){
		return retVal;
	}

	QString errorMessage;
	const sdlauth::CGetPersonalShareTargetsPayload payload = SendModelRequest<sdlauth::CGetPersonalShareTargetsPayload>(gqlRequest, errorMessage);
	if (!errorMessage.isEmpty() || !payload.relatedTenants || !payload.errorMessage.value_or(QString()).isEmpty()){
		return retVal;
	}

	for (const istd::TNullableValue<sdlauth::CRelatedTenant>& item : *payload.relatedTenants){
		if (item){
			const imtauth::RelatedTenantInfo target = ReadRelatedTenant(*item);
			if (!target.tenantId.isEmpty()){
				retVal.append(target);
			}
		}
	}

	if (isReadPtr != nullptr){
		*isReadPtr = true;
	}

	return retVal;
}


bool CRemoteContractControllerComp::FilterBoundAudience(
			const QByteArray& tenantId,
			const QByteArray& productId,
			const QByteArray& contractId,
			const QByteArrayList& userIds,
			QByteArrayList& boundUserIds) const
{
	// The result may be the list asked about
	const QByteArrayList askedIds = userIds;
	boundUserIds.clear();
	if (tenantId.isEmpty() || contractId.isEmpty() || !IsRequestProduct(productId)){
		return false;
	}

	// The authorization server answers about a portion at a time
	constexpr int portionSize = 500;
	for (int index = 0; index < askedIds.size(); index += portionSize){
		sdlauth::FilterBoundAudienceRequestArguments arguments;
		arguments.input.emplace();
		arguments.input->tenantId = tenantId;
		arguments.input->contractId = contractId;
		arguments.input->userIds = imtsdl::ToElementList(askedIds.mid(index, portionSize));

		imtgql::CGqlRequest gqlRequest;
		if (!sdlauth::CFilterBoundAudienceGqlRequest::SetupGqlRequest(gqlRequest, arguments)){
			boundUserIds.clear();

			return false;
		}

		QString errorMessage;
		const sdlauth::CFilterBoundAudiencePayload payload = SendModelRequest<sdlauth::CFilterBoundAudiencePayload>(gqlRequest, errorMessage);
		if (!errorMessage.isEmpty() || !payload.userIds || !payload.errorMessage.value_or(QString()).isEmpty()){
			boundUserIds.clear();

			return false;
		}

		boundUserIds += imtsdl::FromElementList(payload.userIds);
	}

	return true;
}


// protected methods

// reimplemented (sdl::V1_0::imtauth::CContractsGqlHandlerCompBase)

sdl::V1_0::imtauth::CGetAudienceSharingContractsPayload CRemoteContractControllerComp::OnGetAudienceSharingContracts(
			const sdl::V1_0::imtauth::CGetAudienceSharingContractsGqlRequest& /*getAudienceSharingContractsRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CGetAudienceSharingContractsPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CGetPersonalShareTargetsPayload CRemoteContractControllerComp::OnGetPersonalShareTargets(
			const sdl::V1_0::imtauth::CGetPersonalShareTargetsGqlRequest& /*getPersonalShareTargetsRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CGetPersonalShareTargetsPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CFilterBoundAudiencePayload CRemoteContractControllerComp::OnFilterBoundAudience(
			const sdl::V1_0::imtauth::CFilterBoundAudienceGqlRequest& /*filterBoundAudienceRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CFilterBoundAudiencePayload>(gqlRequest, errorMessage);
}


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


sdl::V1_0::imtauth::CGetCounterpartiesPayload CRemoteContractControllerComp::OnGetCounterparties(
			const sdl::V1_0::imtauth::CGetCounterpartiesGqlRequest& /*getCounterpartiesRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CGetCounterpartiesPayload>(gqlRequest, errorMessage);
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


sdl::V1_0::imtauth::CGetContractGrantablePermissionsPayload CRemoteContractControllerComp::OnGetContractGrantablePermissions(
			const sdl::V1_0::imtauth::CGetContractGrantablePermissionsGqlRequest& /*getContractGrantablePermissionsRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CGetContractGrantablePermissionsPayload>(gqlRequest, errorMessage);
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


sdl::V1_0::imtauth::CGetContractMembersPayload CRemoteContractControllerComp::OnGetContractMembers(
			const sdl::V1_0::imtauth::CGetContractMembersGqlRequest& /*getContractMembersRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CGetContractMembersPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CGetContractsPayload CRemoteContractControllerComp::OnGetMemberContracts(
			const sdl::V1_0::imtauth::CGetMemberContractsGqlRequest& /*getMemberContractsRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CGetContractsPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CContractCommandPayload CRemoteContractControllerComp::OnAnswerContract(
			const sdl::V1_0::imtauth::CAnswerContractGqlRequest& /*answerContractRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CContractCommandPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CContractCommandPayload CRemoteContractControllerComp::OnRemindContractMembers(
			const sdl::V1_0::imtauth::CRemindContractMembersGqlRequest& /*remindContractMembersRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CContractCommandPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CGetContractAudiencePayload CRemoteContractControllerComp::OnGetContractAudience(
			const sdl::V1_0::imtauth::CGetContractAudienceGqlRequest& /*getContractAudienceRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CGetContractAudiencePayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CGetContractAudienceCandidatesPayload CRemoteContractControllerComp::OnGetContractAudienceCandidates(
			const sdl::V1_0::imtauth::CGetContractAudienceCandidatesGqlRequest& /*getContractAudienceCandidatesRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CGetContractAudienceCandidatesPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CContractAudienceChangePayload CRemoteContractControllerComp::OnAddContractAudience(
			const sdl::V1_0::imtauth::CAddContractAudienceGqlRequest& /*addContractAudienceRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CContractAudienceChangePayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CContractAudienceChangePayload CRemoteContractControllerComp::OnImportContractAudience(
			const sdl::V1_0::imtauth::CImportContractAudienceGqlRequest& /*importContractAudienceRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CContractAudienceChangePayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CContractAudienceChangePayload CRemoteContractControllerComp::OnRemoveContractAudience(
			const sdl::V1_0::imtauth::CRemoveContractAudienceGqlRequest& /*removeContractAudienceRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CContractAudienceChangePayload>(gqlRequest, errorMessage);
}

sdl::V1_0::imtauth::CGetMyContractsPayload CRemoteContractControllerComp::OnGetMyContracts(
			const sdl::V1_0::imtauth::CGetMyContractsGqlRequest& /*getMyContractsRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CGetMyContractsPayload>(gqlRequest, errorMessage);
}

sdl::V1_0::imtauth::CGetMyContractPayload CRemoteContractControllerComp::OnGetMyContract(
			const sdl::V1_0::imtauth::CGetMyContractGqlRequest& /*getMyContractRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CGetMyContractPayload>(gqlRequest, errorMessage);
}

sdl::V1_0::imtauth::CContractCommandPayload CRemoteContractControllerComp::OnAnswerMyContract(
			const sdl::V1_0::imtauth::CAnswerMyContractGqlRequest& /*answerMyContractRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CContractCommandPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CContractCommandPayload CRemoteContractControllerComp::OnSetContractDocumentDistribution(
			const sdl::V1_0::imtauth::CSetContractDocumentDistributionGqlRequest& /*setContractDocumentDistributionRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CContractCommandPayload>(gqlRequest, errorMessage);
}


// private methods

bool CRemoteContractControllerComp::SetServerContext(const QByteArray& productId, imtgql::CGqlRequest& gqlRequest) const
{
	if (imtgql::CGqlRequestContextManager::GetContext() != nullptr){
		return true;
	}

	const QByteArray serverToken = m_serverCredentialCompPtr.IsValid() ? m_serverCredentialCompPtr->GetServerToken() : QByteArray();
	if (serverToken.isEmpty()){
		return false;
	}

	imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
	contextPtr->SetToken(serverToken);
	contextPtr->SetProductId(productId);
	gqlRequest.SetGqlContext(imtgql::IGqlContextSharedPtr::CreateFromUnique(std::move(contextPtr)));

	return true;
}


} // namespace imtauthgql


