// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CContractControllerComp.h>


// Qt includes
#include <QtCore/QCryptographicHash>
#include <QtCore/QRegularExpression>
#include <QtCore/QSet>

// STL includes
#include <algorithm>

// ImtCore includes
#include <imtauth/ContractState.h>
#include <imtauth/IDocumentShareInfo.h>
#include <imtauth/IUserInfo.h>
#include <imtbase/imtbase.h>
#include <imtsdl/imtsdl.h>
#include <imtsdl/TElementList.h>
#include <imtauthgql/TenantAccess.h>
#include <imtauthgql/imtauthgql.h>
#include <imtgql/IGqlContext.h>
#include <imtgql/imtgql.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Contracts.h>


namespace imtauthgql
{


namespace sdlauth = sdl::V1_0::imtauth;


namespace
{


/// The users one FilterBoundAudience asks about
constexpr int s_maxBoundAudienceUsers = 500;

/// An answer no user of the groups has, after CMA_DECLINED: a state of the members that is no answer selects nobody
constexpr int s_noMemberAnswer = int(imtauth::CMA_DECLINED) + 1;

/// The records of the journal a page has when the request names no number, and at most
constexpr int s_defaultEventCount = 50;
constexpr int s_maxEventCount = 500;


sdlauth::CContractShareDistribution CreateDistributionData(const imtauth::ContractShareDistribution& distribution)
{
	sdlauth::CContractShareDistribution retVal;
	retVal.contractId = distribution.contractId;
	retVal.distributionMode = imtauth::DistributionModeToString(distribution.distributionMode);
	retVal.groupIds = imtsdl::ToElementList(distribution.groupIds);

	return retVal;
}


sdlauth::CRelatedTenant CreateRelatedTenantData(const imtauth::RelatedTenantInfo& relatedTenant)
{
	sdlauth::CRelatedTenant retVal;
	retVal.tenantId = relatedTenant.tenantId;
	retVal.tenantName = relatedTenant.tenantName;
	retVal.isEffective = relatedTenant.isEffective;
	retVal.relatedContractIds = imtsdl::ToElementList(relatedTenant.relatedContractIds);
	retVal.sharingContractIds = imtsdl::ToElementList(relatedTenant.sharingContractIds);
	retVal.sharingContracts.Emplace();
	for (const imtauth::ContractTitle& title : relatedTenant.sharingContracts){
		sdlauth::CContractTitle titleData;
		titleData.contractId = title.contractId;
		titleData.number = title.number;
		titleData.name = title.name;
		retVal.sharingContracts->push_back(titleData);
	}

	retVal.sharingDistributions.Emplace();
	for (const imtauth::ContractShareDistribution& distribution : relatedTenant.sharingDistributions){
		retVal.sharingDistributions->push_back(CreateDistributionData(distribution));
	}

	retVal.relatedSince = imtsdl::ToSdlTime(relatedTenant.relatedSince);

	return retVal;
}


QByteArray ReadProductScope(const imtgql::CGqlRequest& request, const QByteArray& productId)
{
	return productId == QByteArrayLiteral("Puma") && IsSuperuserRequest(request) ? QByteArray() : productId;
}


sdlauth::ContractMemberState ToMemberState(imtauth::ContractMemberAnswer answer)
{
	if (answer == imtauth::CMA_ACCEPTED){
		return sdlauth::ContractMemberState::Accepted;
	}

	if (answer == imtauth::CMA_DECLINED){
		return sdlauth::ContractMemberState::Declined;
	}

	return sdlauth::ContractMemberState::Pending;
}


sdlauth::ContractMemberState ToMemberState(imtauth::ContractAudienceEntry::Answer answer)
{
	if (answer == imtauth::ContractAudienceEntry::A_ACCEPTED){
		return sdlauth::ContractMemberState::Accepted;
	}

	if (answer == imtauth::ContractAudienceEntry::A_DECLINED){
		return sdlauth::ContractMemberState::Declined;
	}

	return sdlauth::ContractMemberState::Pending;
}


}


// protected methods

// reimplemented (sdl::V1_0::imtauth::CContractsGqlHandlerCompBase)

sdlauth::CGetContractsPayload CContractControllerComp::OnGetContracts(
			const sdlauth::CGetContractsGqlRequest& getContractsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdlauth::CGetContractsPayload response;

	const sdlauth::GetContractsRequestArguments arguments = getContractsRequest.GetRequestedArguments();
	const QByteArray tenantId = arguments.input ? arguments.input->tenantId.value_or(QByteArray()) : QByteArray();
	const bool isMyGroupsOnly = arguments.input && arguments.input->myGroupsOnly.value_or(false);

	// A manager sees the contracts of the organization; every user of it, the contracts binding a group of the user
	imtauth::ContractActor actor;
	QString accessError;
	QString memberAccessError;
	const bool isManager = CheckAccess(gqlRequest, tenantId, s_viewContractsPermission, actor, accessError);
	if (!isManager && (!isMyGroupsOnly || !CheckAccess(gqlRequest, tenantId, QByteArray(), actor, memberAccessError))){
		response.errorMessage = accessError;

		return response;
	}

	imtauth::ContractListRequest listRequest;
	listRequest.tenantId = tenantId;
	listRequest.productId = ReadProductScope(gqlRequest, actor.productId);
	listRequest.includeOrganization = isManager && !isMyGroupsOnly;
	listRequest.memberUserId = actor.userId;
	if (arguments.input){
		listRequest.text = arguments.input->text.value_or(QString());
		listRequest.sentOnly = arguments.input->sentOnly.value_or(false);
		listRequest.excludedContractId = arguments.input->excludedContractId.value_or(QByteArray());
		listRequest.counterpartyId = arguments.input->counterpartyId.value_or(QByteArray());
		listRequest.offset = qMax(0, arguments.input->offset.value_or(0));
		listRequest.count = arguments.input->count.has_value() ? qMax(0, *arguments.input->count) : -1;
	}

	imtauth::ContractListPage page;
	if (!m_contractManagerCompPtr->ListContracts(listRequest, page)){
		response.errorMessage = QStringLiteral("The contracts of the organization could not be read");

		return response;
	}

	response.totalCount = page.totalCount;
	response.contracts.Emplace();
	for (const imtauth::IContractInfoSharedPtr& contractPtr : std::as_const(page.contracts)){
		// A contract of the groups selected by its stored state may have ended since: it stays in the page, so that
		// the pages keep their offsets, and shows its state without binding the user
		const bool isMember = page.memberContractIds.contains(contractPtr->GetContractId());
		sdlauth::CContractListItem item = CreateListItem(*contractPtr, tenantId);
		item.isReadOnly = !isManager || contractPtr->GetProductId() != actor.productId;
		item.isMember = isMember;
		// A contract without the personal acceptance asks the user nothing
		if (isMember && contractPtr->IsPersonalAcceptanceRequired()){
			imtauth::ContractMemberAnswer answer = imtauth::CMA_PENDING;
			if (!imtauth::ReadMemberAnswer(*m_contractManagerCompPtr, contractPtr->GetContractId(), actor.userId, answer)){
				response.errorMessage = QStringLiteral("The answers of the user could not be read");

				return response;
			}

			item.memberState = ToMemberState(answer);
		}

		response.contracts->push_back(item);
	}

	if (isManager && !actor.productId.isEmpty()){
		imtauth::IContractPartyPrivateInfoUniquePtr organizationRecordPtr = m_contractManagerCompPtr->GetPrivateInfo(imtauth::GetOrganizationRecordId(actor.productId), tenantId);
		if (!organizationRecordPtr.IsValid()){
			response.errorMessage = QStringLiteral("The records of the organization could not be read");

			return response;
		}

		response.receivedGroupIds = imtsdl::ToElementList(organizationRecordPtr->GetReceivedGroupIds());
	}

	return response;
}


sdlauth::CGetContractPayload CContractControllerComp::OnGetContract(
			const sdlauth::CGetContractGqlRequest& getContractRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdlauth::CGetContractPayload response;

	const sdlauth::GetContractRequestArguments arguments = getContractRequest.GetRequestedArguments();
	const QByteArray tenantId = arguments.input ? arguments.input->tenantId.value_or(QByteArray()) : QByteArray();
	const QByteArray contractId = arguments.input ? arguments.input->contractId.value_or(QByteArray()) : QByteArray();

	// A user of a group bound by an internal contract reads its terms, without the records of the organization
	imtauth::ContractActor actor;
	QString accessError;
	QString memberAccessError;
	const bool isManager = CheckAccess(gqlRequest, tenantId, s_viewContractsPermission, actor, accessError);
	if (!isManager && !CheckAccess(gqlRequest, tenantId, QByteArray(), actor, memberAccessError)){
		response.errorMessage = accessError;

		return response;
	}

	imtauth::IContractInfoUniquePtr contractPtr = ReadPartyContract(contractId, tenantId, ReadProductScope(gqlRequest, actor.productId));
	if (!contractPtr.IsValid()){
		response.errorMessage = isManager ? QStringLiteral("The organization is not a party of the contract") : accessError;

		return response;
	}

	bool isMember = false;
	if (imtauth::IsInternalContract(*contractPtr)){
		bool isRead = false;
		const imtauth::ContractInfoList memberContracts = m_contractManagerCompPtr->GetMemberContracts(actor.userId, tenantId, contractPtr->GetProductId(), &isRead);
		isMember = IsMemberContract(memberContracts, contractId);
		if (!isRead && !isManager){
			response.errorMessage = QStringLiteral("The contracts of the user could not be read");

			return response;
		}
	}

	if (!isManager && !isMember){
		response.errorMessage = accessError;

		return response;
	}

	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	const QByteArray languageId = (contextPtr != nullptr) ? contextPtr->GetLanguageId() : QByteArray();
	response.contract = CreateContractData(*contractPtr, languageId, !isManager);
	response.contract->isReadOnly = !isManager || contractPtr->GetProductId() != actor.productId;
	// A contract without the personal acceptance asks the user nothing, unless it addresses the user, who may refuse it
	bool isAnswerAsked = false;
	if (isMember && !IsAnswerAsked(*contractPtr, actor.userId, isAnswerAsked)){
		response.errorMessage = QStringLiteral("The list of the users of the contract could not be read");

		return response;
	}

	if (isMember && isAnswerAsked){
		imtauth::ContractMemberAnswer answer = imtauth::CMA_PENDING;
		if (!imtauth::ReadMemberAnswer(*m_contractManagerCompPtr, contractPtr->GetContractId(), actor.userId, answer)){
			response.errorMessage = QStringLiteral("The answer of the user could not be read");

			return response;
		}

		response.contract->memberState = ToMemberState(answer);
	}

	if (!isManager){
		return response;
	}

	imtauth::IContractPartyPrivateInfoUniquePtr privateInfoPtr = m_contractManagerCompPtr->GetPrivateInfo(contractId, tenantId);
	if (!privateInfoPtr.IsValid()){
		response.errorMessage = QStringLiteral("The records of the organization could not be read");

		return response;
	}

	sdlauth::CContractPrivateInfo privateData;
	privateData.internalNumber = privateInfoPtr->GetInternalNumber();
	privateData.responsibleUserId = privateInfoPtr->GetResponsibleUserId();
	privateData.notes = privateInfoPtr->GetNotes();
	privateData.reminderDays = privateInfoPtr->GetReminderDays();
	if (privateInfoPtr->GetDocumentDistributionMode() >= 0){
		privateData.documentDistributionMode = imtauth::DistributionModeToString(privateInfoPtr->GetDocumentDistributionMode());
	}
	privateData.documentGroupIds = imtsdl::ToElementList(privateInfoPtr->GetDocumentGroupIds());
	privateData.updatedAt = imtsdl::ToSdlTime(privateInfoPtr->GetUpdatedAt());
	privateData.attachments.Emplace();
	for (const imtauth::IContractInfo::Attachment& attachment : privateInfoPtr->GetAttachments()){
		sdlauth::CContractAttachment attachmentData;
		attachmentData.attachmentId = attachment.attachmentId;
		attachmentData.fileName = attachment.fileName;
		attachmentData.mimeType = attachment.mimeType;
		attachmentData.fileSize = int(attachment.size);
		attachmentData.contentHash = QString::fromUtf8(attachment.contentHash);
		attachmentData.addedByTenantId = attachment.addedByTenantId;
		attachmentData.addedByUserId = attachment.addedByUserId;
		attachmentData.addedAt = imtsdl::ToSdlTime(attachment.addedAt);
		attachmentData.replacesAttachmentId = attachment.replacesAttachmentId;
		attachmentData.isReplaced = attachment.isReplaced;
		attachmentData.isInternal = true;
		privateData.attachments->push_back(attachmentData);
	}

	privateData.allocationGroups.Emplace();
	for (const imtauth::IContractPartyPrivateInfo::AllocationGroups& entry : privateInfoPtr->GetAllocationGroups()){
		sdlauth::CContractAllocationGroups groupsData;
		groupsData.allocationId = entry.allocationId;
		groupsData.groupIds = imtsdl::ToElementList(entry.groupIds);
		privateData.allocationGroups->push_back(groupsData);
	}

	privateData.receivedGroupsChosen = privateInfoPtr->IsReceivedGroupsChosen();
	privateData.receivedGroupIds = imtsdl::ToElementList(privateInfoPtr->GetReceivedGroupIds());
	imtauth::IContractPartyPrivateInfoUniquePtr organizationRecordPtr = m_contractManagerCompPtr->GetPrivateInfo(imtauth::GetOrganizationRecordId(contractPtr->GetProductId()), tenantId);
	if (!organizationRecordPtr.IsValid()){
		response.errorMessage = QStringLiteral("The records of the organization could not be read");

		return response;
	}

	privateData.organizationReceivedGroupIds = imtsdl::ToElementList(organizationRecordPtr->GetReceivedGroupIds());

	response.privateInfo = privateData;

	return response;
}


sdlauth::CGetContractEventsPayload CContractControllerComp::OnGetContractEvents(
			const sdlauth::CGetContractEventsGqlRequest& getContractEventsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdlauth::CGetContractEventsPayload response;

	const sdlauth::GetContractEventsRequestArguments arguments = getContractEventsRequest.GetRequestedArguments();
	const QByteArray tenantId = arguments.input ? arguments.input->tenantId.value_or(QByteArray()) : QByteArray();
	const QByteArray contractId = arguments.input ? arguments.input->contractId.value_or(QByteArray()) : QByteArray();

	imtauth::ContractActor actor;
	QString accessError;
	if (!CheckAccess(gqlRequest, tenantId, s_viewContractsPermission, actor, accessError)){
		response.errorMessage = accessError;

		return response;
	}

	if (!ReadPartyContract(contractId, tenantId, ReadProductScope(gqlRequest, actor.productId)).IsValid()){
		response.errorMessage = QStringLiteral("The organization is not a party of the contract");

		return response;
	}

	imtauth::ContractEventListRequest listRequest;
	listRequest.contractId = contractId;
	listRequest.tenantId = tenantId;
	listRequest.offset = qMax(0, arguments.input->offset.value_or(0));
	listRequest.count = qBound(1, arguments.input->count.value_or(s_defaultEventCount), s_maxEventCount);
	if (arguments.input->eventTypes){
		for (const auto& eventType : *arguments.input->eventTypes){
			if (eventType){
				listRequest.eventTypes.append(int(imtsdl::ConvertEnum<imtauth::IContractEventInfo::EventType>(*eventType)));
			}
		}
	}

	imtauth::ContractEventPage page;
	if (!m_contractManagerCompPtr->ListEvents(listRequest, page)){
		response.errorMessage = QStringLiteral("The journal of the contract could not be read");

		return response;
	}

	// The names of the organizations once for the page: a journal names few of them
	QHash<QByteArray, QString> tenantNames;
	const auto tenantName = [this, &tenantNames](const QByteArray& id){
		auto found = tenantNames.constFind(id);
		if (found == tenantNames.constEnd()){
			imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(id);
			found = tenantNames.insert(id, tenantPtr.IsValid() ? tenantPtr->GetTenantName() : QString());
		}

		return *found;
	};

	response.totalCount = page.totalCount;
	response.events.Emplace();
	for (const imtauth::IContractEventInfoSharedPtr& eventPtr : std::as_const(page.events)){
		sdlauth::CContractEvent eventData;
		eventData.id = eventPtr->GetEventId();
		eventData.eventType = imtsdl::ConvertEnum<sdlauth::ContractEventType>(eventPtr->GetEventType());
		eventData.tenantId = eventPtr->GetTenantId();
		eventData.tenantName = eventPtr->GetTenantId().isEmpty() ? QString() : tenantName(eventPtr->GetTenantId());
		eventData.userId = eventPtr->GetUserId();
		eventData.userName = eventPtr->GetUserName();
		eventData.time = imtsdl::ToSdlTime(eventPtr->GetTime());
		eventData.revision = eventPtr->GetRevision();
		eventData.comment = eventPtr->GetComment();
		if (!eventPtr->GetPeerTenantId().isEmpty()){
			eventData.peerTenantId = eventPtr->GetPeerTenantId();
			eventData.peerTenantName = tenantName(eventPtr->GetPeerTenantId());
		}
		eventData.subjectId = eventPtr->GetSubjectId();
		eventData.isPrivate = eventPtr->IsPrivate();
		response.events->push_back(eventData);
	}

	return response;
}


sdlauth::CGetContractAttachmentPayload CContractControllerComp::OnGetContractAttachment(
			const sdlauth::CGetContractAttachmentGqlRequest& getContractAttachmentRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdlauth::CGetContractAttachmentPayload response;

	const sdlauth::GetContractAttachmentRequestArguments arguments = getContractAttachmentRequest.GetRequestedArguments();
	const QByteArray tenantId = arguments.input ? arguments.input->tenantId.value_or(QByteArray()) : QByteArray();
	const QByteArray contractId = arguments.input ? arguments.input->contractId.value_or(QByteArray()) : QByteArray();
	const QByteArray attachmentId = arguments.input ? arguments.input->attachmentId.value_or(QByteArray()) : QByteArray();

	imtauth::ContractActor actor;
	QString accessError;
	QString memberAccessError;
	const bool isManager = CheckAccess(gqlRequest, tenantId, s_viewContractsPermission, actor, accessError);
	if (!isManager && !CheckAccess(gqlRequest, tenantId, QByteArray(), actor, memberAccessError)){
		response.errorMessage = accessError;

		return response;
	}

	imtauth::IContractInfoUniquePtr contractPtr = ReadPartyContract(contractId, tenantId, ReadProductScope(gqlRequest, actor.productId));
	if (!contractPtr.IsValid()){
		response.errorMessage = isManager ? QStringLiteral("The organization is not a party of the contract") : accessError;

		return response;
	}

	const auto attachments = contractPtr->GetAttachments();
	const int attachmentIndex = imtauth::FindContractAttachment(attachments, attachmentId);
	bool isKnown = attachmentIndex >= 0;
	if (!isManager){
		bool isRead = false;
		const imtauth::ContractInfoList memberContracts = imtauth::IsInternalContract(*contractPtr)
					? m_contractManagerCompPtr->GetMemberContracts(actor.userId, tenantId, contractPtr->GetProductId(), &isRead)
					: imtauth::ContractInfoList();
		if (!isRead || !IsMemberContract(memberContracts, contractId)){
			response.errorMessage = accessError;

			return response;
		}

		// Members read the terms they answer, not the organization's files or later attachments.
		isKnown = isKnown && !attachments[attachmentIndex].isReplaced && imtauth::IsTermsAttachment(*contractPtr, attachments[attachmentIndex]);
	}
	else if (!isKnown){
		imtauth::IContractPartyPrivateInfoUniquePtr privateInfoPtr = m_contractManagerCompPtr->GetPrivateInfo(contractId, tenantId);
		isKnown = privateInfoPtr.IsValid() && imtauth::FindContractAttachment(privateInfoPtr->GetAttachments(), attachmentId) >= 0;
	}

	QByteArray data;
	QString fileName;
	QString mimeType;
	if (!isKnown || !m_attachmentStorageCompPtr->GetAttachment(attachmentId, data, fileName, mimeType)){
		response.errorMessage = QStringLiteral("The attachment is not available");

		return response;
	}

	response.fileName = fileName;
	response.mimeType = mimeType;
	response.data = QString::fromLatin1(data.toBase64());

	return response;
}


sdlauth::CGetRelatedTenantsPayload CContractControllerComp::OnGetRelatedTenants(
			const sdlauth::CGetRelatedTenantsGqlRequest& getRelatedTenantsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdlauth::CGetRelatedTenantsPayload response;

	const sdlauth::GetRelatedTenantsRequestArguments arguments = getRelatedTenantsRequest.GetRequestedArguments();
	const QByteArray tenantId = arguments.input ? arguments.input->tenantId.value_or(QByteArray()) : QByteArray();

	// Any member of an organization knows whom it is linked to; the terms need the permission to view the contracts
	QString accessError;
	if (!HasTenantIsolationAccess(*m_tenantManagerCompPtr, m_membershipManagerCompPtr.GetPtr(), gqlRequest, tenantId, accessError)){
		response.errorMessage = accessError;

		return response;
	}

	QString tenantName;
	bool isRead = false;
	const imtauth::RelatedTenantInfos relatedTenants = m_relationshipProviderCompPtr->GetRelatedTenants(tenantId, imtgql::GetRequestProductId(gqlRequest), &tenantName, &isRead);
	if (!isRead){
		response.errorMessage = QStringLiteral("The contracts of the organization could not be read");

		return response;
	}

	response.tenantName = tenantName;
	response.relatedTenants.Emplace();
	for (const imtauth::RelatedTenantInfo& relatedTenant : relatedTenants){
		response.relatedTenants->push_back(CreateRelatedTenantData(relatedTenant));
	}

	return response;
}


sdlauth::CGetAudienceSharingContractsPayload CContractControllerComp::OnGetAudienceSharingContracts(
			const sdlauth::CGetAudienceSharingContractsGqlRequest& getAudienceSharingContractsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdlauth::CGetAudienceSharingContractsPayload response;

	const sdlauth::GetAudienceSharingContractsRequestArguments arguments = getAudienceSharingContractsRequest.GetRequestedArguments();
	const QByteArray tenantId = arguments.input ? arguments.input->tenantId.value_or(QByteArray()) : QByteArray();

	// What the organization gets is known to its members, as whom it is linked to
	QString accessError;
	if (!HasTenantIsolationAccess(*m_tenantManagerCompPtr, m_membershipManagerCompPtr.GetPtr(), gqlRequest, tenantId, accessError)){
		response.errorMessage = accessError;

		return response;
	}

	bool isRead = false;
	const imtauth::AudienceSharingContracts contracts = m_relationshipProviderCompPtr->GetAudienceSharingContracts(tenantId, imtgql::GetRequestProductId(gqlRequest), &isRead);
	if (!isRead){
		response.errorMessage = QStringLiteral("The contracts of the organization could not be read");

		return response;
	}

	response.contracts.Emplace();
	for (const imtauth::AudienceSharingContract& contract : contracts){
		sdlauth::CAudienceSharingContract contractData;
		contractData.contractId = contract.title.contractId;
		contractData.number = contract.title.number;
		contractData.name = contract.title.name;
		contractData.isAcceptanceRequired = contract.isAcceptanceRequired;
		contractData.audienceRevision = int(contract.audienceRevision);
		if (!contract.distribution.contractId.isEmpty()){
			contractData.distribution = CreateDistributionData(contract.distribution);
		}

		response.contracts->push_back(contractData);
	}

	return response;
}


sdlauth::CGetPersonalShareTargetsPayload CContractControllerComp::OnGetPersonalShareTargets(
			const sdlauth::CGetPersonalShareTargetsGqlRequest& getPersonalShareTargetsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdlauth::CGetPersonalShareTargetsPayload response;

	const sdlauth::GetPersonalShareTargetsRequestArguments arguments = getPersonalShareTargetsRequest.GetRequestedArguments();
	const QByteArray contractId = arguments.input ? arguments.input->contractId.value_or(QByteArray()) : QByteArray();

	// Only the asking user's own contracts, from wherever it works
	imtauth::ContractActor actor;
	QString error;
	if (!ReadUserActor(gqlRequest, actor, error)){
		response.errorMessage = error;

		return response;
	}

	if (actor.productId.isEmpty()){
		response.errorMessage = QStringLiteral("The product of the contracts is required");

		return response;
	}

	bool isRead = false;
	const imtauth::RelatedTenantInfos targets = m_relationshipProviderCompPtr->GetPersonalShareTargets(actor.userId, actor.productId, contractId, &isRead);
	if (!isRead){
		response.errorMessage = QStringLiteral("The contracts of the user could not be read");

		return response;
	}

	response.relatedTenants.Emplace();
	for (const imtauth::RelatedTenantInfo& target : targets){
		response.relatedTenants->push_back(CreateRelatedTenantData(target));
	}

	return response;
}


sdlauth::CFilterBoundAudiencePayload CContractControllerComp::OnFilterBoundAudience(
			const sdlauth::CFilterBoundAudienceGqlRequest& filterBoundAudienceRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdlauth::CFilterBoundAudiencePayload response;

	const sdlauth::FilterBoundAudienceRequestArguments arguments = filterBoundAudienceRequest.GetRequestedArguments();
	const sdlauth::CFilterBoundAudienceInput input = arguments.input ? *arguments.input : sdlauth::CFilterBoundAudienceInput();
	const QByteArray tenantId = input.tenantId.value_or(QByteArray());
	const QByteArrayList userIds = imtsdl::FromElementList(input.userIds);
	if (userIds.size() > s_maxBoundAudienceUsers){
		response.errorMessage = QStringLiteral("Ask about at most %1 users at a time").arg(s_maxBoundAudienceUsers);

		return response;
	}

	QString accessError;
	if (!HasTenantIsolationAccess(*m_tenantManagerCompPtr, m_membershipManagerCompPtr.GetPtr(), gqlRequest, tenantId, accessError)){
		response.errorMessage = accessError;

		return response;
	}

	QByteArrayList boundUserIds;
	if (!m_relationshipProviderCompPtr->FilterBoundAudience(tenantId, imtgql::GetRequestProductId(gqlRequest), input.contractId.value_or(QByteArray()), userIds, boundUserIds)){
		response.errorMessage = QStringLiteral("The list of the users of the contract could not be read");

		return response;
	}

	response.userIds = imtsdl::ToElementList(boundUserIds);

	return response;
}


sdlauth::CGetContractPartyCandidatesPayload CContractControllerComp::OnGetContractPartyCandidates(
			const sdlauth::CGetContractPartyCandidatesGqlRequest& getContractPartyCandidatesRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdlauth::CGetContractPartyCandidatesPayload response;

	const sdlauth::GetContractPartyCandidatesRequestArguments arguments = getContractPartyCandidatesRequest.GetRequestedArguments();
	const sdlauth::CGetContractPartyCandidatesInput input = arguments.input ? *arguments.input : sdlauth::CGetContractPartyCandidatesInput();

	imtauth::ContractPartyCandidateListRequest listRequest;
	listRequest.tenantId = input.tenantId.value_or(QByteArray());
	listRequest.text = input.text.value_or(QString());
	listRequest.offset = qMax(0, input.offset.value_or(0));
	listRequest.count = input.count.has_value() ? qMax(0, *input.count) : -1;
	listRequest.excludedTenantIds = imtsdl::FromElementList(input.excludedTenantIds);

	imtauth::ContractActor actor;
	QString accessError;
	if (!CheckAccess(gqlRequest, listRequest.tenantId, s_editContractsPermission, actor, accessError)){
		response.errorMessage = accessError;

		return response;
	}

	listRequest.productId = actor.productId;

	imtauth::ContractPartyCandidatePage page;
	const bool isRead = m_partyCandidateProviderCompPtr.IsValid()
				? m_partyCandidateProviderCompPtr->ListPartyCandidates(listRequest, page)
				: CollectPartyCandidates(listRequest, page);
	if (!isRead){
		response.errorMessage = QStringLiteral("The candidates could not be read");

		return response;
	}

	response.totalCount = page.totalCount;
	response.candidates.Emplace();
	for (const imtauth::ContractPartyCandidate& candidate : std::as_const(page.candidates)){
		sdlauth::CContractPartyCandidate candidateData;
		candidateData.tenantId = candidate.tenantId;
		candidateData.tenantName = candidate.tenantName;
		candidateData.channel = candidate.isInAddressBook ? sdlauth::ContractPartyChannel::AddressBook : sdlauth::ContractPartyChannel::CoParty;
		response.candidates->push_back(candidateData);
	}

	return response;
}


bool CContractControllerComp::CollectPartyCandidates(
			const imtauth::ContractPartyCandidateListRequest& request,
			imtauth::ContractPartyCandidatePage& page) const
{
	page = imtauth::ContractPartyCandidatePage();

	QList<QByteArray> candidateIds;
	QSet<QByteArray> addressBookIds;
	QSet<QByteArray> skippedIds(request.excludedTenantIds.cbegin(), request.excludedTenantIds.cend());
	skippedIds.insert(request.tenantId);
	auto addCandidate = [&candidateIds, &skippedIds](const QByteArray& candidateId){
		if (!candidateId.isEmpty() && !skippedIds.contains(candidateId)){
			skippedIds.insert(candidateId);
			candidateIds.append(candidateId);
		}
	};

	for (const QByteArray& connectionId : m_connectionManagerCompPtr->GetConnectionIds(request.tenantId)){
		imtauth::ITenantConnectionInfoUniquePtr connectionPtr = m_connectionManagerCompPtr->GetConnection(connectionId);
		if (connectionPtr.IsValid()){
			const QByteArray partnerId = (connectionPtr->GetTenantAId() == request.tenantId) ? connectionPtr->GetTenantBId() : connectionPtr->GetTenantAId();
			addCandidate(partnerId);
			addressBookIds.insert(partnerId);
		}
	}

	bool isRead = false;
	const QDateTime now = QDateTime::currentDateTimeUtc();
	for (const imtauth::IContractInfoSharedPtr& contractPtr : m_contractManagerCompPtr->GetContractsOfParty(request.tenantId, request.productId, &isRead)){
		const imtauth::ContractState state = imtauth::ComputeContractState(*contractPtr, now).state;
		if (state == imtauth::CS_SIGNED || state == imtauth::CS_ACTIVE){
			for (const QByteArray& partyId : imtauth::GetContractPartyTenantIds(*contractPtr)){
				addCandidate(partyId);
			}
		}
	}

	if (!isRead){
		return false;
	}

	const QString text = request.text.trimmed();
	QList<imtauth::ContractPartyCandidate> candidates;
	for (const QByteArray& candidateId : std::as_const(candidateIds)){
		imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(candidateId);
		if (!tenantPtr.IsValid() || !tenantPtr->IsActive()){
			continue;
		}

		imtauth::ContractPartyCandidate candidate;
		candidate.tenantId = candidateId;
		candidate.tenantName = tenantPtr->GetTenantName();
		candidate.isInAddressBook = addressBookIds.contains(candidateId);
		if (text.isEmpty() || candidate.tenantName.contains(text, Qt::CaseInsensitive)){
			candidates.append(candidate);
		}
	}

	// The order of the database: by the name, then by the ID
	std::sort(candidates.begin(), candidates.end(), [](const imtauth::ContractPartyCandidate& first, const imtauth::ContractPartyCandidate& second){
		return (first.tenantName != second.tenantName) ? first.tenantName < second.tenantName : first.tenantId < second.tenantId;
	});

	page.totalCount = int(candidates.size());
	const int offset = qMin(qMax(0, request.offset), page.totalCount);
	page.candidates = candidates.mid(offset, request.count < 0 ? -1 : request.count);

	return true;
}


sdlauth::CGetCounterpartiesPayload CContractControllerComp::OnGetCounterparties(
			const sdlauth::CGetCounterpartiesGqlRequest& getCounterpartiesRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdlauth::CGetCounterpartiesPayload response;

	const sdlauth::GetCounterpartiesRequestArguments arguments = getCounterpartiesRequest.GetRequestedArguments();
	const sdlauth::CGetCounterpartiesInput input = arguments.input ? *arguments.input : sdlauth::CGetCounterpartiesInput();

	imtauth::CounterpartyListRequest listRequest;
	listRequest.tenantId = input.tenantId.value_or(QByteArray());
	listRequest.text = input.text.value_or(QString());
	listRequest.activeOnly = input.activeOnly.value_or(false);
	listRequest.offset = qMax(0, input.offset.value_or(0));
	listRequest.count = input.count.has_value() ? qMax(0, *input.count) : -1;

	// The counterparties show every contract of the organization: its manager sees them
	imtauth::ContractActor actor;
	QString accessError;
	if (!CheckAccess(gqlRequest, listRequest.tenantId, s_viewContractsPermission, actor, accessError)){
		response.errorMessage = accessError;

		return response;
	}

	listRequest.productId = ReadProductScope(gqlRequest, actor.productId);

	imtauth::CounterpartyPage page;
	const bool isRead = m_counterpartyProviderCompPtr.IsValid()
				? m_counterpartyProviderCompPtr->ListCounterparties(listRequest, page)
				: CollectCounterparties(listRequest, page);
	if (!isRead){
		response.errorMessage = QStringLiteral("The counterparties could not be read");

		return response;
	}

	response.totalCount = page.totalCount;
	response.counterparties.Emplace();
	for (const imtauth::Counterparty& counterparty : std::as_const(page.counterparties)){
		sdlauth::CCounterparty counterpartyData;
		counterpartyData.id = counterparty.tenantId;
		counterpartyData.name = counterparty.name;
		counterpartyData.kind = sdlauth::CounterpartyKind::Organization;
		counterpartyData.isActive = counterparty.isActive;
		counterpartyData.isInAddressBook = counterparty.isInAddressBook;
		counterpartyData.activeContractCount = counterparty.activeContractCount;
		counterpartyData.pendingContractCount = counterparty.pendingContractCount;
		counterpartyData.endedContractCount = counterparty.endedContractCount;
		counterpartyData.since = imtsdl::ToSdlTime(counterparty.since);
		counterpartyData.lastChangedAt = imtsdl::ToSdlTime(counterparty.lastChangedAt);
		response.counterparties->push_back(counterpartyData);
	}

	return response;
}


bool CContractControllerComp::CollectCounterparties(
			const imtauth::CounterpartyListRequest& request,
			imtauth::CounterpartyPage& page) const
{
	page = imtauth::CounterpartyPage();

	bool isRead = false;
	const imtauth::ContractInfoList contracts = m_contractManagerCompPtr->GetContractsOfParty(request.tenantId, request.productId, &isRead);
	if (!isRead){
		return false;
	}

	QHash<QByteArray, imtauth::Counterparty> counterparties;
	QHash<QByteArray, bool> organizationIds;
	const QDateTime now = QDateTime::currentDateTimeUtc();
	for (const imtauth::IContractInfoSharedPtr& contractPtr : contracts){
		const imtauth::ContractState state = imtauth::ComputeContractState(*contractPtr, now).state;
		int imtauth::Counterparty::* counter = nullptr;
		if (state == imtauth::CS_SIGNED || state == imtauth::CS_ACTIVE){
			counter = &imtauth::Counterparty::activeContractCount;
		}
		else if (state == imtauth::CS_NEGOTIATION || state == imtauth::CS_SIGNING){
			counter = &imtauth::Counterparty::pendingContractCount;
		}
		else if (state == imtauth::CS_EXPIRED || state == imtauth::CS_TERMINATED || state == imtauth::CS_SUPERSEDED){
			counter = &imtauth::Counterparty::endedContractCount;
		}
		else{
			continue;
		}

		for (const QByteArray& partyId : imtauth::GetContractPartyTenantIds(*contractPtr)){
			if (partyId.isEmpty() || partyId == request.tenantId){
				continue;
			}

			// A group of an internal contract is no organization
			if (!organizationIds.contains(partyId)){
				imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(partyId);
				organizationIds.insert(partyId, tenantPtr.IsValid());
				if (tenantPtr.IsValid()){
					imtauth::Counterparty counterparty;
					counterparty.tenantId = partyId;
					counterparty.name = tenantPtr->GetTenantName();
					counterparty.isActive = tenantPtr->IsActive();
					counterparties.insert(partyId, counterparty);
				}
			}

			if (!organizationIds.value(partyId)){
				continue;
			}

			imtauth::Counterparty& counterparty = counterparties[partyId];
			++(counterparty.*counter);
			const QDateTime submittedAt = contractPtr->GetSubmittedAt();
			if (submittedAt.isValid() && (!counterparty.since.isValid() || submittedAt < counterparty.since)){
				counterparty.since = submittedAt;
			}
			if (contractPtr->GetUpdatedAt() > counterparty.lastChangedAt){
				counterparty.lastChangedAt = contractPtr->GetUpdatedAt();
			}
		}
	}

	const QString text = request.text.trimmed();
	QList<imtauth::Counterparty> selected;
	for (const imtauth::Counterparty& counterparty : std::as_const(counterparties)){
		if (!text.isEmpty() && !counterparty.name.contains(text, Qt::CaseInsensitive)){
			continue;
		}
		if (request.activeOnly && counterparty.activeContractCount == 0){
			continue;
		}

		selected.append(counterparty);
	}

	// The order of the database: by the name, then by the ID
	std::sort(selected.begin(), selected.end(), [](const imtauth::Counterparty& first, const imtauth::Counterparty& second){
		return (first.name != second.name) ? first.name < second.name : first.tenantId < second.tenantId;
	});

	page.totalCount = int(selected.size());
	if (request.count == 0){
		return true;
	}

	const int offset = qMin(qMax(0, request.offset), page.totalCount);
	page.counterparties = selected.mid(offset, request.count < 0 ? -1 : request.count);

	// The address book of the organizations of the page only
	if (!page.counterparties.isEmpty()){
		QSet<QByteArray> partnerIds;
		for (const QByteArray& connectionId : m_connectionManagerCompPtr->GetConnectionIds(request.tenantId)){
			imtauth::ITenantConnectionInfoUniquePtr connectionPtr = m_connectionManagerCompPtr->GetConnection(connectionId);
			if (connectionPtr.IsValid() && connectionPtr->GetStatus() == imtauth::ITenantConnectionInfo::CS_ACTIVE){
				partnerIds.insert((connectionPtr->GetTenantAId() == request.tenantId) ? connectionPtr->GetTenantBId() : connectionPtr->GetTenantAId());
			}
		}

		for (imtauth::Counterparty& counterparty : page.counterparties){
			counterparty.isInAddressBook = partnerIds.contains(counterparty.tenantId);
		}
	}

	return true;
}


sdlauth::CGetContractGrantablePermissionsPayload CContractControllerComp::OnGetContractGrantablePermissions(
			const sdlauth::CGetContractGrantablePermissionsGqlRequest& getContractGrantablePermissionsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdlauth::CGetContractGrantablePermissionsPayload response;

	const sdlauth::GetContractGrantablePermissionsRequestArguments arguments = getContractGrantablePermissionsRequest.GetRequestedArguments();
	const QByteArray tenantId = arguments.input ? arguments.input->tenantId.value_or(QByteArray()) : QByteArray();

	imtauth::ContractActor actor;
	QString error;
	if (!CheckAccess(gqlRequest, tenantId, s_giveContractPermissionsPermission, actor, error)){
		response.errorMessage = error;

		return response;
	}

	QByteArrayList permissionIds;
	if (!m_contractManagerCompPtr->GetGrantablePermissions(actor, permissionIds, error)){
		response.errorMessage = error;

		return response;
	}

	response.permissionIds = imtsdl::ToElementList(permissionIds);

	return response;
}


sdlauth::CGetContractAllocationTargetsPayload CContractControllerComp::OnGetContractAllocationTargets(
			const sdlauth::CGetContractAllocationTargetsGqlRequest& getContractAllocationTargetsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdlauth::CGetContractAllocationTargetsPayload response;

	const sdlauth::GetContractAllocationTargetsRequestArguments arguments = getContractAllocationTargetsRequest.GetRequestedArguments();
	const sdlauth::CGetContractAllocationTargetsInput input = arguments.input ? *arguments.input : sdlauth::CGetContractAllocationTargetsInput();
	const QByteArray templateRoleId = input.templateRoleId.value_or(QByteArray());

	imtauth::ContractActor actor;
	QString error;
	if (!CheckAccess(gqlRequest, input.tenantId.value_or(QByteArray()), s_giveContractPermissionsPermission, actor, error)){
		response.errorMessage = error;

		return response;
	}

	QList<AllocationTargetRow> rows;
	if (!CollectAllocationTargets(actor, templateRoleId, ReadTargetFilter(input.filter), imtgql::GetRequestLanguageId(gqlRequest), rows, error)){
		response.errorMessage = error;

		return response;
	}

	int notGivenCount = 0;
	for (const AllocationTargetRow& row : std::as_const(rows)){
		notGivenCount += row.isGiven ? 0 : 1;
	}

	response.totalCount = int(rows.size());
	response.notGivenCount = notGivenCount;

	const int offset = qMax(0, input.offset.value_or(0));
	const int count = input.count.value_or(0) > 0 ? *input.count : int(rows.size());
	response.targets.Emplace();
	for (int i = offset; i < rows.size() && i < offset + count; ++i){
		const AllocationTargetRow& row = rows[i];

		sdlauth::CContractAllocationTarget targetData;
		targetData.contractId = row.contractId;
		targetData.number = row.number;
		targetData.name = row.name;
		targetData.state = imtsdl::ConvertEnum<sdlauth::ContractState>(row.state);
		targetData.granteeTenantId = row.granteeTenantId;
		targetData.granteeName = row.granteeName;
		targetData.granteeRoleId = row.granteeRoleId;
		targetData.granteeRoleName = row.granteeRoleName;
		targetData.isGiven = row.isGiven;
		response.targets->push_back(targetData);
	}

	return response;
}


sdlauth::CGetContractMembersPayload CContractControllerComp::OnGetContractMembers(
			const sdlauth::CGetContractMembersGqlRequest& getContractMembersRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdlauth::CGetContractMembersPayload response;

	const sdlauth::GetContractMembersRequestArguments arguments = getContractMembersRequest.GetRequestedArguments();
	const sdlauth::CGetContractMembersInput input = arguments.input ? *arguments.input : sdlauth::CGetContractMembersInput();
	const QByteArray tenantId = input.tenantId.value_or(QByteArray());
	const QByteArray contractId = input.contractId.value_or(QByteArray());

	// The answers of the users are seen by who sees both the contracts and the groups
	imtauth::ContractActor actor;
	QString error;
	if (!CheckAccess(gqlRequest, tenantId, s_viewContractsPermission, actor, error)
				|| !HasTenantManageAccess(*m_tenantManagerCompPtr, m_membershipManagerCompPtr.GetPtr(), gqlRequest, tenantId, {s_viewOrganizationGroupsPermission}, error)){
		response.errorMessage = error;

		return response;
	}

	imtauth::IContractInfoUniquePtr contractPtr = ReadPartyContract(contractId, tenantId, ReadProductScope(gqlRequest, actor.productId));
	if (!contractPtr.IsValid() || !imtauth::IsInternalContract(*contractPtr) || contractPtr->GetInitiatorTenantId() != tenantId){
		response.errorMessage = QStringLiteral("The contract binds no groups of the organization");

		return response;
	}

	// Selected, counted and cut by the contract manager: a group can have tens of thousands of users
	imtauth::ContractMemberListRequest listRequest;
	listRequest.contractId = contractId;
	listRequest.offset = qMax(0, input.offset.value_or(0));
	listRequest.count = input.count.value_or(0) > 0 ? *input.count : -1;
	if (input.state){
		listRequest.answer = (*input.state == sdlauth::ContractMemberState::Accepted)
					? int(imtauth::CMA_ACCEPTED)
					: (*input.state == sdlauth::ContractMemberState::Declined)
								? int(imtauth::CMA_DECLINED)
								: (*input.state == sdlauth::ContractMemberState::Pending) ? int(imtauth::CMA_PENDING) : s_noMemberAnswer;
	}

	imtauth::ContractMemberPage page;
	if (!m_contractManagerCompPtr->ListContractMembers(listRequest, page)){
		response.errorMessage = QStringLiteral("The users of the groups could not be read");

		return response;
	}

	QHash<QByteArray, QString> groupNames;
	for (const imtauth::IContractInfo::Party& party : contractPtr->GetParties()){
		if (party.kind == imtauth::IContractInfo::PK_GROUP){
			groupNames.insert(party.tenantId, party.tenantName);
		}
	}

	response.members.Emplace();
	for (const imtauth::ContractMemberRow& row : std::as_const(page.rows)){
		sdlauth::CContractMember memberData;
		memberData.userId = row.member.userId;
		memberData.userName = row.member.userName;
		memberData.groupIds = imtsdl::ToElementList(row.member.groupIds);
		QList<QString> memberGroupNames;
		for (const QByteArray& groupId : row.member.groupIds){
			memberGroupNames.append(groupNames.value(groupId));
		}

		memberData.groupNames = imtsdl::ToElementList(memberGroupNames);
		memberData.state = ToMemberState(imtauth::ContractMemberAnswer(row.answer));
		if (row.answer != imtauth::CMA_PENDING){
			memberData.answeredAt = imtsdl::ToSdlTime(row.answeredAt);
			memberData.comment = row.comment;
		}

		response.members->push_back(memberData);
	}

	response.totalCount = page.totalCount;
	response.memberCount = page.memberCount;
	response.acceptedCount = page.acceptedCount;
	response.unansweredCount = page.memberCount - page.acceptedCount - page.declinedCount;

	return response;
}


sdlauth::CGetContractsPayload CContractControllerComp::OnGetMemberContracts(
			const sdlauth::CGetMemberContractsGqlRequest& getMemberContractsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdlauth::CGetContractsPayload response;

	const sdlauth::GetMemberContractsRequestArguments arguments = getMemberContractsRequest.GetRequestedArguments();
	const QByteArray tenantId = arguments.input ? arguments.input->tenantId.value_or(QByteArray()) : QByteArray();

	// Every user of the organization sees the contracts that bind a group of the user
	imtauth::ContractActor actor;
	QString accessError;
	if (!CheckAccess(gqlRequest, tenantId, QByteArray(), actor, accessError)){
		response.errorMessage = accessError;

		return response;
	}

	bool isRead = false;
	const imtauth::ContractInfoList contracts = m_contractManagerCompPtr->GetMemberContracts(actor.userId, tenantId, actor.productId, &isRead);
	if (!isRead){
		response.errorMessage = QStringLiteral("The contracts of the user could not be read");

		return response;
	}

	response.contracts.Emplace();
	for (const imtauth::IContractInfoSharedPtr& contractPtr : contracts){
		sdlauth::CContractListItem item = CreateListItem(*contractPtr, tenantId);
		item.isReadOnly = true;
		item.isMember = true;
		bool isAnswerAsked = false;
		if (!IsAnswerAsked(*contractPtr, actor.userId, isAnswerAsked)){
			response.errorMessage = QStringLiteral("The lists of the users of the contracts could not be read");

			return response;
		}

		if (isAnswerAsked){
			imtauth::ContractMemberAnswer answer = imtauth::CMA_PENDING;
			if (!imtauth::ReadMemberAnswer(*m_contractManagerCompPtr, contractPtr->GetContractId(), actor.userId, answer)){
				response.errorMessage = QStringLiteral("The answers of the user could not be read");

				return response;
			}

			item.memberState = ToMemberState(answer);
		}

		response.contracts->push_back(item);
	}

	return response;
}


sdlauth::CContractCommandPayload CContractControllerComp::OnCreateContract(
			const sdlauth::CCreateContractGqlRequest& createContractRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdlauth::CContractCommandPayload response;
	response.success = false;

	const sdlauth::CreateContractRequestArguments arguments = createContractRequest.GetRequestedArguments();
	const QByteArray tenantId = arguments.input ? arguments.input->tenantId.value_or(QByteArray()) : QByteArray();

	imtauth::ContractActor actor;
	QString error;
	if (!CheckAccess(gqlRequest, tenantId, s_editContractsPermission, actor, error)){
		response.errorMessage = error;

		return response;
	}

	imtauth::IContractInfoUniquePtr draftPtr = m_contractFactoryCompPtr.CreateInstance();
	if (!draftPtr.IsValid() || !arguments.input->draft || !CreateDraft(*arguments.input->draft, *draftPtr, error)){
		response.errorMessage = error.isEmpty() ? QStringLiteral("The draft is missing") : error;

		return response;
	}

	const QByteArray contractId = m_contractManagerCompPtr->CreateContract(actor, *draftPtr, error);
	if (contractId.isEmpty()){
		response.errorMessage = error;

		return response;
	}

	imtauth::IContractInfoUniquePtr contractPtr = m_contractManagerCompPtr->GetContract(contractId);
	response.success = true;
	response.contractId = contractId;
	response.revision = contractPtr.IsValid() ? contractPtr->GetRevision() : 0;

	return response;
}


sdlauth::CContractCommandPayload CContractControllerComp::OnUpdateContract(
			const sdlauth::CUpdateContractGqlRequest& updateContractRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::UpdateContractRequestArguments arguments = updateContractRequest.GetRequestedArguments();
	if (!arguments.input || !arguments.input->draft){
		sdlauth::CContractCommandPayload response;
		response.success = false;
		response.errorMessage = QStringLiteral("The draft is missing");

		return response;
	}

	const sdlauth::CUpdateContractInput& input = *arguments.input;
	const QByteArray contractId = input.contractId.value_or(QByteArray());

	return RunCommand(gqlRequest, input.tenantId.value_or(QByteArray()), contractId, s_editContractsPermission,
				[&](const imtauth::ContractActor& actor, QString& error){
		imtauth::IContractInfoUniquePtr draftPtr = m_contractFactoryCompPtr.CreateInstance();
		if (!draftPtr.IsValid() || !CreateDraft(*input.draft, *draftPtr, error)){
			return false;
		}

		draftPtr->SetContractId(contractId);

		return m_contractManagerCompPtr->UpdateContract(actor, *draftPtr, input.revision.value_or(0), error);
	});
}


sdlauth::CContractCommandPayload CContractControllerComp::OnAddContractPartyByCode(
			const sdlauth::CAddContractPartyByCodeGqlRequest& addContractPartyByCodeRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::AddContractPartyByCodeRequestArguments arguments = addContractPartyByCodeRequest.GetRequestedArguments();
	const sdlauth::CAddContractPartyByCodeInput input = arguments.input ? *arguments.input : sdlauth::CAddContractPartyByCodeInput();
	const QByteArray contractId = input.contractId.value_or(QByteArray());

	return RunCommand(gqlRequest, input.tenantId.value_or(QByteArray()), contractId, s_editContractsPermission,
				[&](const imtauth::ContractActor& actor, QString& error){
		return m_contractManagerCompPtr->AddPartyByCode(
					actor,
					contractId,
					input.revision.value_or(0),
					input.connectionCode.value_or(QString()),
					input.roleId.value_or(QByteArray()),
					error);
	});
}


#define IMT_CONTRACT_COMMAND_INPUT(RequestClass, ArgumentsClass, request) \
	const sdlauth::ArgumentsClass arguments = request.GetRequestedArguments(); \
	const sdlauth::CContractCommandInput input = arguments.input ? *arguments.input : sdlauth::CContractCommandInput(); \
	const QByteArray tenantId = input.tenantId.value_or(QByteArray()); \
	const QByteArray contractId = input.contractId.value_or(QByteArray()); \
	const int revision = input.revision.value_or(0); \
	const QString comment = input.comment.value_or(QString()); \
	Q_UNUSED(revision); \
	Q_UNUSED(comment);


sdlauth::CContractCommandPayload CContractControllerComp::OnRemoveContract(
			const sdlauth::CRemoveContractGqlRequest& removeContractRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	IMT_CONTRACT_COMMAND_INPUT(CRemoveContractGqlRequest, RemoveContractRequestArguments, removeContractRequest)

	return RunCommand(gqlRequest, tenantId, QByteArray(), s_editContractsPermission, [&](const imtauth::ContractActor& actor, QString& error){
		return m_contractManagerCompPtr->RemoveContract(actor, contractId, error);
	});
}


sdlauth::CContractCommandPayload CContractControllerComp::OnSubmitContract(
			const sdlauth::CSubmitContractGqlRequest& submitContractRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	IMT_CONTRACT_COMMAND_INPUT(CSubmitContractGqlRequest, SubmitContractRequestArguments, submitContractRequest)

	return RunCommand(gqlRequest, tenantId, contractId, s_editContractsPermission, [&](const imtauth::ContractActor& actor, QString& error){
		return m_contractManagerCompPtr->SubmitContract(actor, contractId, revision, error);
	});
}


sdlauth::CContractCommandPayload CContractControllerComp::OnCancelContract(
			const sdlauth::CCancelContractGqlRequest& cancelContractRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	IMT_CONTRACT_COMMAND_INPUT(CCancelContractGqlRequest, CancelContractRequestArguments, cancelContractRequest)

	return RunCommand(gqlRequest, tenantId, contractId, s_editContractsPermission, [&](const imtauth::ContractActor& actor, QString& error){
		return m_contractManagerCompPtr->CancelContract(actor, contractId, comment, error);
	});
}


sdlauth::CContractCommandPayload CContractControllerComp::OnRequestContractChanges(
			const sdlauth::CRequestContractChangesGqlRequest& requestContractChangesRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	IMT_CONTRACT_COMMAND_INPUT(CRequestContractChangesGqlRequest, RequestContractChangesRequestArguments, requestContractChangesRequest)

	return RunCommand(gqlRequest, tenantId, contractId, s_editContractsPermission, [&](const imtauth::ContractActor& actor, QString& error){
		return m_contractManagerCompPtr->RequestChanges(actor, contractId, revision, comment, error);
	});
}


sdlauth::CContractCommandPayload CContractControllerComp::OnApproveContract(
			const sdlauth::CApproveContractGqlRequest& approveContractRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	IMT_CONTRACT_COMMAND_INPUT(CApproveContractGqlRequest, ApproveContractRequestArguments, approveContractRequest)

	return RunCommand(gqlRequest, tenantId, contractId, s_approveContractsPermission, [&](const imtauth::ContractActor& actor, QString& error){
		return m_contractManagerCompPtr->ApproveContract(actor, contractId, revision, error);
	});
}


sdlauth::CContractCommandPayload CContractControllerComp::OnSignContract(
			const sdlauth::CSignContractGqlRequest& signContractRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::SignContractRequestArguments arguments = signContractRequest.GetRequestedArguments();
	const sdlauth::CSignContractInput input = arguments.input ? *arguments.input : sdlauth::CSignContractInput();
	const QByteArray contractId = input.contractId.value_or(QByteArray());

	imtauth::ContractSignatureRequest signature;
	signature.position = input.position.value_or(QString());

	return RunCommand(gqlRequest, input.tenantId.value_or(QByteArray()), contractId, s_signContractsPermission, [&](const imtauth::ContractActor& actor, QString& error){
		return m_contractManagerCompPtr->SignContract(actor, contractId, input.revision.value_or(0), signature, error);
	});
}


sdlauth::CContractCommandPayload CContractControllerComp::OnDeclineContract(
			const sdlauth::CDeclineContractGqlRequest& declineContractRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	IMT_CONTRACT_COMMAND_INPUT(CDeclineContractGqlRequest, DeclineContractRequestArguments, declineContractRequest)

	return RunCommand(gqlRequest, tenantId, contractId, s_signContractsPermission, [&](const imtauth::ContractActor& actor, QString& error){
		return m_contractManagerCompPtr->DeclineContract(actor, contractId, comment, error);
	});
}


sdlauth::CContractCommandPayload CContractControllerComp::OnGiveContractNotice(
			const sdlauth::CGiveContractNoticeGqlRequest& giveContractNoticeRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::GiveContractNoticeRequestArguments arguments = giveContractNoticeRequest.GetRequestedArguments();
	const sdlauth::CGiveContractNoticeInput input = arguments.input ? *arguments.input : sdlauth::CGiveContractNoticeInput();
	const QByteArray contractId = input.contractId.value_or(QByteArray());

	return RunCommand(gqlRequest, input.tenantId.value_or(QByteArray()), contractId, s_signContractsPermission, [&](const imtauth::ContractActor& actor, QString& error){
		return m_contractManagerCompPtr->GiveNotice(actor, contractId, input.reason.value_or(QString()), input.isImmediate.value_or(false), error);
	});
}


sdlauth::CContractCommandPayload CContractControllerComp::OnRevokeContractNotice(
			const sdlauth::CRevokeContractNoticeGqlRequest& revokeContractNoticeRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	IMT_CONTRACT_COMMAND_INPUT(CRevokeContractNoticeGqlRequest, RevokeContractNoticeRequestArguments, revokeContractNoticeRequest)

	return RunCommand(gqlRequest, tenantId, contractId, s_signContractsPermission, [&](const imtauth::ContractActor& actor, QString& error){
		return m_contractManagerCompPtr->RevokeNotice(actor, contractId, error);
	});
}


sdlauth::CContractCommandPayload CContractControllerComp::OnGiveContractNonRenewalNotice(
			const sdlauth::CGiveContractNonRenewalNoticeGqlRequest& giveContractNonRenewalNoticeRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	IMT_CONTRACT_COMMAND_INPUT(CGiveContractNonRenewalNoticeGqlRequest, GiveContractNonRenewalNoticeRequestArguments, giveContractNonRenewalNoticeRequest)

	return RunCommand(gqlRequest, tenantId, contractId, s_signContractsPermission, [&](const imtauth::ContractActor& actor, QString& error){
		return m_contractManagerCompPtr->GiveNonRenewalNotice(actor, contractId, error);
	});
}


sdlauth::CContractCommandPayload CContractControllerComp::OnGiveContractPermissions(
			const sdlauth::CGiveContractPermissionsGqlRequest& giveContractPermissionsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::GiveContractPermissionsRequestArguments arguments = giveContractPermissionsRequest.GetRequestedArguments();
	const sdlauth::CGiveContractPermissionsInput input = arguments.input ? *arguments.input : sdlauth::CGiveContractPermissionsInput();
	const QByteArray contractId = input.contractId.value_or(QByteArray());

	imtauth::IContractInfo::Allocation allocation;
	allocation.granteeTenantId = input.granteeTenantId.value_or(QByteArray());
	allocation.templateRoleId = input.templateRoleId.value_or(QByteArray());
	allocation.permissionIds = imtsdl::FromElementList(input.permissionIds);
	allocation.validUntil = imtsdl::FromSdlTime(input.validUntil);
	allocation.comment = input.comment.value_or(QString());

	return RunCommand(gqlRequest, input.tenantId.value_or(QByteArray()), contractId, s_giveContractPermissionsPermission, [&](const imtauth::ContractActor& actor, QString& error){
		imtauth::IContractInfoUniquePtr contractPtr = m_contractManagerCompPtr->GetContract(contractId);
		if (contractPtr.IsValid() && !CheckGroupGranteeAccess(gqlRequest, actor.tenantId, *contractPtr, allocation.granteeTenantId, error)){
			return false;
		}

		return m_contractManagerCompPtr->GiveAllocation(actor, contractId, allocation, error);
	});
}


sdlauth::CGiveContractPermissionsToManyPayload CContractControllerComp::OnGiveContractPermissionsToMany(
			const sdlauth::CGiveContractPermissionsToManyGqlRequest& giveContractPermissionsToManyRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdlauth::CGiveContractPermissionsToManyPayload response;
	response.success = false;

	const sdlauth::GiveContractPermissionsToManyRequestArguments arguments = giveContractPermissionsToManyRequest.GetRequestedArguments();
	const sdlauth::CGiveContractPermissionsToManyInput input = arguments.input ? *arguments.input : sdlauth::CGiveContractPermissionsToManyInput();

	imtauth::ContractActor actor;
	QString error;
	if (!CheckAccess(gqlRequest, input.tenantId.value_or(QByteArray()), s_giveContractPermissionsPermission, actor, error)){
		response.errorMessage = error;

		return response;
	}

	imtauth::IContractInfo::Allocation allocation;
	allocation.templateRoleId = input.templateRoleId.value_or(QByteArray());
	allocation.permissionIds = imtsdl::FromElementList(input.permissionIds);
	allocation.validUntil = imtsdl::FromSdlTime(input.validUntil);
	allocation.comment = input.comment.value_or(QString());

	imtauth::ContractAllocationTargets targets;
	if (input.allMatching.value_or(false)){
		// Everybody found gets the same template: permissions chosen one by one are given to parties picked one by one
		if (allocation.templateRoleId.isEmpty()){
			response.errorMessage = QStringLiteral("The template of a role is given to every party found; other permissions to the parties ticked");

			return response;
		}

		QList<AllocationTargetRow> rows;
		AllocationTargetFilter filter = ReadTargetFilter(input.filter);
		filter.onlyNotGiven = true;
		if (!CollectAllocationTargets(actor, allocation.templateRoleId, filter, imtgql::GetRequestLanguageId(gqlRequest), rows, error)){
			response.errorMessage = error;

			return response;
		}

		for (const AllocationTargetRow& row : std::as_const(rows)){
			imtauth::ContractAllocationTarget target;
			target.contractId = row.contractId;
			target.granteeTenantId = row.granteeTenantId;
			targets.append(target);
		}
	}
	else if (input.targets){
		for (const istd::TNullableValue<sdlauth::CContractAllocationTargetInput>& item : *input.targets){
			if (!item){
				continue;
			}

			imtauth::ContractAllocationTarget target;
			target.contractId = item->contractId.value_or(QByteArray());
			target.granteeTenantId = item->granteeTenantId.value_or(QByteArray());
			targets.append(target);
		}
	}

	if (targets.isEmpty()){
		response.errorMessage = QStringLiteral("Choose the parties receiving the permissions");

		return response;
	}

	for (const imtauth::ContractAllocationTarget& target : std::as_const(targets)){
		imtauth::IContractInfoUniquePtr contractPtr = m_contractManagerCompPtr->GetContract(target.contractId);
		if (contractPtr.IsValid() && !CheckGroupGranteeAccess(gqlRequest, actor.tenantId, *contractPtr, target.granteeTenantId, error)){
			response.errorMessage = error;

			return response;
		}
	}

	imtauth::ContractAllocationResults results;
	if (!m_contractManagerCompPtr->GiveAllocations(actor, allocation, targets, results, error)){
		response.errorMessage = error;

		return response;
	}

	response.success = true;
	response.results.Emplace();
	for (const imtauth::ContractAllocationResult& result : results){
		sdlauth::CContractAllocationResult resultData;
		resultData.contractId = result.contractId;
		resultData.granteeTenantId = result.granteeTenantId;
		resultData.allocationId = result.allocationId;
		resultData.status = result.status == imtauth::ContractAllocationResult::RS_DONE
					? sdlauth::ContractAllocationResultStatus::Done
					: (result.status == imtauth::ContractAllocationResult::RS_UNCHANGED ? sdlauth::ContractAllocationResultStatus::Unchanged : sdlauth::ContractAllocationResultStatus::Failed);
		resultData.errorMessage = result.errorMessage;
		response.results->push_back(resultData);
	}

	return response;
}


sdlauth::CContractCommandPayload CContractControllerComp::OnWithdrawContractPermissions(
			const sdlauth::CWithdrawContractPermissionsGqlRequest& withdrawContractPermissionsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::WithdrawContractPermissionsRequestArguments arguments = withdrawContractPermissionsRequest.GetRequestedArguments();
	const sdlauth::CWithdrawContractPermissionsInput input = arguments.input ? *arguments.input : sdlauth::CWithdrawContractPermissionsInput();
	const QByteArray contractId = input.contractId.value_or(QByteArray());

	return RunCommand(gqlRequest, input.tenantId.value_or(QByteArray()), contractId, s_giveContractPermissionsPermission, [&](const imtauth::ContractActor& actor, QString& error){
		const QByteArray allocationId = input.allocationId.value_or(QByteArray());
		imtauth::IContractInfoUniquePtr contractPtr = m_contractManagerCompPtr->GetContract(contractId);
		if (contractPtr.IsValid()){
			const imtauth::IContractInfo::Allocations allocations = contractPtr->GetAllocations();
			const int allocationIndex = imtauth::FindContractAllocation(allocations, allocationId);
			if (allocationIndex >= 0 && !CheckGroupGranteeAccess(gqlRequest, actor.tenantId, *contractPtr, allocations[allocationIndex].granteeTenantId, error)){
				return false;
			}
		}

		return m_contractManagerCompPtr->WithdrawAllocation(actor, contractId, allocationId, error);
	});
}


sdlauth::CContractCommandPayload CContractControllerComp::OnAddContractAttachment(
			const sdlauth::CAddContractAttachmentGqlRequest& addContractAttachmentRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::AddContractAttachmentRequestArguments arguments = addContractAttachmentRequest.GetRequestedArguments();
	const sdlauth::CAddContractAttachmentInput input = arguments.input ? *arguments.input : sdlauth::CAddContractAttachmentInput();
	const QByteArray contractId = input.contractId.value_or(QByteArray());

	return RunCommand(gqlRequest, input.tenantId.value_or(QByteArray()), contractId, s_editContractsPermission, [&](const imtauth::ContractActor& actor, QString& error){
		const QByteArray data = QByteArray::fromBase64(input.data.value_or(QString()).toLatin1());
		if (data.isEmpty() || data.size() > *m_maxAttachmentSizeAttrPtr){
			error = QStringLiteral("An attachment is a file of at most %1 bytes").arg(*m_maxAttachmentSizeAttrPtr);

			return false;
		}

		// The file is checked as a party first, so no file of an outsider is stored
		if (!ReadPartyContract(contractId, actor.tenantId, actor.productId).IsValid()){
			error = QStringLiteral("The organization is not a party of the contract");

			return false;
		}

		imtauth::IContractInfo::Attachment attachment;
		attachment.fileName = input.fileName.value_or(QString()).trimmed();
		attachment.mimeType = input.mimeType.value_or(QString());
		attachment.size = data.size();
		attachment.contentHash = QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex();
		attachment.replacesAttachmentId = input.replacesAttachmentId.value_or(QByteArray());
		attachment.attachmentId = m_attachmentStorageCompPtr->StoreAttachment(data, attachment.fileName, attachment.mimeType);
		if (attachment.attachmentId.isEmpty()){
			error = QStringLiteral("The file could not be stored");

			return false;
		}

		if (!m_contractManagerCompPtr->AddAttachment(actor, contractId, attachment, input.isInternal.value_or(false), error)){
			m_attachmentStorageCompPtr->DeleteAttachment(attachment.attachmentId);

			return false;
		}

		return true;
	});
}


sdlauth::CContractCommandPayload CContractControllerComp::OnSetContractPrivateInfo(
			const sdlauth::CSetContractPrivateInfoGqlRequest& setContractPrivateInfoRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::SetContractPrivateInfoRequestArguments arguments = setContractPrivateInfoRequest.GetRequestedArguments();
	const sdlauth::CSetContractPrivateInfoInput input = arguments.input ? *arguments.input : sdlauth::CSetContractPrivateInfoInput();
	const QByteArray contractId = input.contractId.value_or(QByteArray());

	return RunCommand(gqlRequest, input.tenantId.value_or(QByteArray()), contractId, s_editContractsPermission, [&](const imtauth::ContractActor& actor, QString& error){
		const imtauth::ContractPrivateInfoUpdate update{input.internalNumber, input.responsibleUserId, input.notes, input.reminderDays};
		return m_contractManagerCompPtr->SetPrivateInfo(actor, contractId, update, error);
	});
}


sdlauth::CContractCommandPayload CContractControllerComp::OnSetContractAllocationGroups(
			const sdlauth::CSetContractAllocationGroupsGqlRequest& setContractAllocationGroupsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::SetContractAllocationGroupsRequestArguments arguments = setContractAllocationGroupsRequest.GetRequestedArguments();
	const sdlauth::CSetContractAllocationGroupsInput input = arguments.input ? *arguments.input : sdlauth::CSetContractAllocationGroupsInput();
	const QByteArray contractId = input.contractId.value_or(QByteArray());

	return RunCommand(gqlRequest, input.tenantId.value_or(QByteArray()), contractId, s_distributeContractPermissionsPermission, [&](const imtauth::ContractActor& actor, QString& error){
		return m_contractManagerCompPtr->SetReceivedGroups(
					actor,
					contractId,
					input.allocationId.value_or(QByteArray()),
					input.inherit.value_or(false),
					imtsdl::FromElementList(input.groupIds),
					error);
	});
}


sdlauth::CContractCommandPayload CContractControllerComp::OnSetContractDocumentDistribution(
			const sdlauth::CSetContractDocumentDistributionGqlRequest& setContractDocumentDistributionRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::SetContractDocumentDistributionRequestArguments arguments = setContractDocumentDistributionRequest.GetRequestedArguments();
	const sdlauth::CSetContractDocumentDistributionInput input = arguments.input ? *arguments.input : sdlauth::CSetContractDocumentDistributionInput();
	const QByteArray contractId = input.contractId.value_or(QByteArray());

	// No mode leaves the decision to the product; the contract default is no decision for a contract
	const QString modeName = input.distributionMode.value_or(QString());
	const int distributionMode = modeName.isEmpty() ? -1 : imtauth::DistributionModeFromString(modeName);
	if ((!modeName.isEmpty() && distributionMode < 0) || distributionMode == imtauth::IDocumentShareInfo::DDM_CONTRACT_DEFAULT){
		sdlauth::CContractCommandPayload response;
		response.success = false;
		response.errorMessage = QStringLiteral("Invalid distribution '%1'").arg(modeName);

		return response;
	}

	return RunCommand(gqlRequest, input.tenantId.value_or(QByteArray()), contractId, s_distributeContractPermissionsPermission, [&](const imtauth::ContractActor& actor, QString& error){
		return m_contractManagerCompPtr->SetDocumentDistribution(actor, contractId, distributionMode, imtsdl::FromElementList(input.groupIds), error);
	});
}


sdlauth::CContractCommandPayload CContractControllerComp::OnAddContractDocumentEvents(
			const sdlauth::CAddContractDocumentEventsGqlRequest& addContractDocumentEventsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdlauth::CContractCommandPayload response;
	response.success = false;

	// The server of a product proves itself by its token; it tells the events of the contracts of its product only
	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	const QByteArray productId = contextPtr != nullptr ? imtgql::GetSenderServerProductId(*contextPtr) : QByteArray();
	if (productId.isEmpty()){
		response.errorMessage = QStringLiteral("The events of the documents come from the server of a product only");

		return response;
	}

	const sdlauth::AddContractDocumentEventsRequestArguments arguments = addContractDocumentEventsRequest.GetRequestedArguments();
	imtauth::ContractDocumentEvents events;
	if (arguments.input && arguments.input->events){
		for (const istd::TNullableValue<sdlauth::CContractDocumentEventInput>& item : *arguments.input->events){
			if (!item){
				continue;
			}

			imtauth::ContractDocumentEvent event;
			event.eventId = item->eventId.value_or(QByteArray());
			event.contractId = item->contractId.value_or(QByteArray());
			event.eventType = item->eventType ? imtsdl::ConvertEnum<imtauth::IContractEventInfo::EventType>(*item->eventType) : imtauth::IContractEventInfo::ET_CREATED;
			event.tenantId = item->tenantId.value_or(QByteArray());
			event.peerTenantId = item->peerTenantId.value_or(QByteArray());
			event.userId = item->userId.value_or(QByteArray());
			event.userName = item->userName.value_or(QString());
			event.comment = item->comment.value_or(QString());
			events.append(event);
		}
	}

	QString error;
	bool isRetryable = false;
	const bool isRecorded = m_contractManagerCompPtr->RecordDocumentEvents(productId, events, error, &isRetryable);
	response.success = isRecorded;
	if (!isRecorded){
		response.errorMessage = error;
		response.isRetryable = isRetryable;
	}

	return response;
}


sdlauth::CContractCommandPayload CContractControllerComp::OnAnswerContract(
			const sdlauth::CAnswerContractGqlRequest& answerContractRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::AnswerContractRequestArguments arguments = answerContractRequest.GetRequestedArguments();
	const sdlauth::CAnswerContractInput input = arguments.input ? *arguments.input : sdlauth::CAnswerContractInput();
	const QByteArray contractId = input.contractId.value_or(QByteArray());

	// The user answers for itself: the manager checks the user is in a bound group
	return RunCommand(gqlRequest, input.tenantId.value_or(QByteArray()), contractId, QByteArray(), [&](const imtauth::ContractActor& actor, QString& error){
		return m_contractManagerCompPtr->AnswerContract(
					actor,
					contractId,
					input.revision.value_or(0),
					input.isAccepted.value_or(false),
					input.comment.value_or(QString()),
					error);
	});
}


sdlauth::CContractCommandPayload CContractControllerComp::OnRemindContractMembers(
			const sdlauth::CRemindContractMembersGqlRequest& remindContractMembersRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	IMT_CONTRACT_COMMAND_INPUT(CRemindContractMembersGqlRequest, RemindContractMembersRequestArguments, remindContractMembersRequest)

	return RunCommand(gqlRequest, tenantId, contractId, s_editContractsPermission, [&](const imtauth::ContractActor& actor, QString& error){
		return m_contractManagerCompPtr->RemindContractMembers(actor, contractId, error);
	});
}


sdlauth::CGetContractAudiencePayload CContractControllerComp::OnGetContractAudience(
			const sdlauth::CGetContractAudienceGqlRequest& getContractAudienceRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdlauth::CGetContractAudiencePayload response;

	const sdlauth::GetContractAudienceRequestArguments arguments = getContractAudienceRequest.GetRequestedArguments();
	const sdlauth::CGetContractAudienceInput input = arguments.input ? *arguments.input : sdlauth::CGetContractAudienceInput();
	const QByteArray tenantId = input.tenantId.value_or(QByteArray());
	const QByteArray contractId = input.contractId.value_or(QByteArray());

	// The answers of the users are seen by who sees both the contracts and the groups, as the answers of the groups
	imtauth::ContractActor actor;
	QString error;
	if (!CheckAccess(gqlRequest, tenantId, s_viewContractsPermission, actor, error)
				|| !HasTenantManageAccess(*m_tenantManagerCompPtr, m_membershipManagerCompPtr.GetPtr(), gqlRequest, tenantId, {s_viewOrganizationGroupsPermission}, error)){
		response.errorMessage = error;

		return response;
	}

	if (!ReadAudienceContract(contractId, tenantId, ReadProductScope(gqlRequest, actor.productId), error).IsValid()){
		response.errorMessage = error;

		return response;
	}

	imtauth::ContractAudienceListRequest request;
	request.contractId = contractId;
	request.text = input.text.value_or(QString());
	if (input.state){
		request.answer = *input.state == sdlauth::ContractMemberState::Accepted
					? imtauth::ContractAudienceEntry::A_ACCEPTED
					: (*input.state == sdlauth::ContractMemberState::Declined ? imtauth::ContractAudienceEntry::A_DECLINED : imtauth::ContractAudienceEntry::A_PENDING);
	}

	// A page, never the whole list: it can have tens of thousands of users
	constexpr int s_maxPageSize = 500;
	request.offset = qMax(0, input.offset.value_or(0));
	request.count = qBound(1, input.count.value_or(50), s_maxPageSize);

	imtauth::ContractAudiencePage page;
	if (!m_contractAudienceCompPtr->ListAudience(request, page)){
		response.errorMessage = QStringLiteral("The users of the contract could not be read");

		return response;
	}

	response.users.Emplace();
	for (const imtauth::ContractAudienceEntry& entry : std::as_const(page.entries)){
		sdlauth::CContractAudienceUser userData;
		userData.userId = entry.userId;
		userData.userName = entry.userName;
		userData.source = imtsdl::ConvertEnum<sdlauth::ContractAudienceSource>(entry.source);
		userData.addedAt = imtsdl::ToSdlTime(entry.addedAt);
		if (entry.acceptanceRequired >= 0){
			userData.acceptanceRequired = entry.acceptanceRequired > 0;
		}

		userData.state = entry.answer == imtauth::ContractAudienceEntry::A_ACCEPTED
					? sdlauth::ContractMemberState::Accepted
					: (entry.answer == imtauth::ContractAudienceEntry::A_DECLINED ? sdlauth::ContractMemberState::Declined : sdlauth::ContractMemberState::Pending);
		userData.answeredAt = imtsdl::ToSdlTime(entry.answeredAt);
		userData.comment = entry.comment;

		response.users->push_back(userData);
	}

	response.totalCount = page.totalCount;
	response.audienceCount = page.audienceCount;
	response.acceptedCount = page.acceptedCount;
	response.declinedCount = page.declinedCount;

	return response;
}


sdlauth::CGetContractAudienceCandidatesPayload CContractControllerComp::OnGetContractAudienceCandidates(
			const sdlauth::CGetContractAudienceCandidatesGqlRequest& getContractAudienceCandidatesRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdlauth::CGetContractAudienceCandidatesPayload response;

	const sdlauth::GetContractAudienceCandidatesRequestArguments arguments = getContractAudienceCandidatesRequest.GetRequestedArguments();
	const sdlauth::CGetContractAudienceCandidatesInput input = arguments.input ? *arguments.input : sdlauth::CGetContractAudienceCandidatesInput();
	const QByteArray tenantId = input.tenantId.value_or(QByteArray());
	const QByteArray contractId = input.contractId.value_or(QByteArray());

	// Who chooses the users of a contract sees the users it can choose
	imtauth::ContractActor actor;
	QString error;
	if (!CheckAccess(gqlRequest, tenantId, s_editContractsPermission, actor, error)
				|| !ReadAudienceContract(contractId, tenantId, ReadProductScope(gqlRequest, actor.productId), error).IsValid()){
		response.errorMessage = error;

		return response;
	}

	constexpr int s_maxPageSize = 100;
	imtauth::ContractAudienceCandidateRequest request;
	request.tenantId = tenantId;
	request.contractId = contractId;
	request.text = input.text.value_or(QString());
	request.offset = qMax(0, input.offset.value_or(0));
	request.count = qBound(1, input.count.value_or(20), s_maxPageSize);

	imtauth::ContractAudienceCandidatePage page;
	if (!m_contractAudienceCompPtr->ListCandidates(request, page)){
		response.errorMessage = QStringLiteral("The users of the organization could not be read");

		return response;
	}

	response.candidates.Emplace();
	for (const imtauth::ContractAudienceCandidate& candidate : std::as_const(page.candidates)){
		sdlauth::CContractAudienceCandidate candidateData;
		candidateData.userId = candidate.userId;
		candidateData.userName = candidate.userName;
		candidateData.isMember = candidate.isMember;
		response.candidates->push_back(candidateData);
	}

	response.totalCount = page.totalCount;

	return response;
}


sdlauth::CContractAudienceChangePayload CContractControllerComp::OnAddContractAudience(
			const sdlauth::CAddContractAudienceGqlRequest& addContractAudienceRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::AddContractAudienceRequestArguments arguments = addContractAudienceRequest.GetRequestedArguments();
	const sdlauth::CAddContractAudienceInput input = arguments.input ? *arguments.input : sdlauth::CAddContractAudienceInput();

	imtauth::ContractAudienceAddRequest request;
	request.contractId = input.contractId.value_or(QByteArray());
	request.acceptanceRequired = input.acceptanceRequired ? (*input.acceptanceRequired ? 1 : 0) : -1;
	if (input.allCreatedUsers.value_or(false)){
		request.source = imtauth::ContractAudienceEntry::S_CREATED_USERS;
	}
	else{
		request.userIds = imtsdl::FromElementList(input.userIds);
	}

	// A selection of a page goes by its IDs; all the users the organization created go by the source
	constexpr int s_maxUserIds = 10000;

	return RunAudienceCommand(gqlRequest, input.tenantId.value_or(QByteArray()), [&](const imtauth::ContractActor& actor, imtauth::ContractAudienceChange& change, QString& error){
		if (request.userIds.size() > s_maxUserIds){
			error = QStringLiteral("At most %1 users are added at once").arg(s_maxUserIds);

			return false;
		}

		return m_contractManagerCompPtr->AddContractAudience(actor, request, change, error);
	});
}


sdlauth::CContractAudienceChangePayload CContractControllerComp::OnImportContractAudience(
			const sdlauth::CImportContractAudienceGqlRequest& importContractAudienceRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::ImportContractAudienceRequestArguments arguments = importContractAudienceRequest.GetRequestedArguments();
	const sdlauth::CImportContractAudienceInput input = arguments.input ? *arguments.input : sdlauth::CImportContractAudienceInput();

	imtauth::ContractAudienceAddRequest request;
	request.contractId = input.contractId.value_or(QByteArray());
	request.source = imtauth::ContractAudienceEntry::S_IMPORT;
	request.acceptanceRequired = input.acceptanceRequired ? (*input.acceptanceRequired ? 1 : 0) : -1;
	static const QRegularExpression s_separators(QStringLiteral("[\\r\\n,;\\t]+"));
	for (const QString& identifier : input.text.value_or(QString()).split(s_separators, Qt::SkipEmptyParts)){
		const QString trimmed = identifier.trimmed();
		if (!trimmed.isEmpty()){
			request.identifiers.append(trimmed);
		}
	}

	constexpr int s_maxIdentifiers = 50000;

	return RunAudienceCommand(gqlRequest, input.tenantId.value_or(QByteArray()), [&](const imtauth::ContractActor& actor, imtauth::ContractAudienceChange& change, QString& error){
		if (request.identifiers.isEmpty()){
			error = QStringLiteral("The text names no users");

			return false;
		}

		if (request.identifiers.size() > s_maxIdentifiers){
			error = QStringLiteral("At most %1 users are imported at once").arg(s_maxIdentifiers);

			return false;
		}

		return m_contractManagerCompPtr->AddContractAudience(actor, request, change, error);
	});
}


sdlauth::CContractAudienceChangePayload CContractControllerComp::OnRemoveContractAudience(
			const sdlauth::CRemoveContractAudienceGqlRequest& removeContractAudienceRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::RemoveContractAudienceRequestArguments arguments = removeContractAudienceRequest.GetRequestedArguments();
	const sdlauth::CRemoveContractAudienceInput input = arguments.input ? *arguments.input : sdlauth::CRemoveContractAudienceInput();
	const QByteArray contractId = input.contractId.value_or(QByteArray());
	const QByteArrayList userIds = imtsdl::FromElementList(input.userIds);

	constexpr int s_maxUserIds = 10000;

	return RunAudienceCommand(gqlRequest, input.tenantId.value_or(QByteArray()), [&](const imtauth::ContractActor& actor, imtauth::ContractAudienceChange& change, QString& error){
		if (userIds.size() > s_maxUserIds){
			error = QStringLiteral("At most %1 users are removed at once").arg(s_maxUserIds);

			return false;
		}

		return m_contractManagerCompPtr->RemoveContractAudience(actor, contractId, userIds, change, error);
	});
}


sdlauth::CGetMyContractsPayload CContractControllerComp::OnGetMyContracts(
			const sdlauth::CGetMyContractsGqlRequest& getMyContractsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdlauth::CGetMyContractsPayload response;

	const sdlauth::GetMyContractsRequestArguments arguments = getMyContractsRequest.GetRequestedArguments();
	const sdlauth::CGetMyContractsInput input = arguments.input ? *arguments.input : sdlauth::CGetMyContractsInput();

	// Every signed in user reads its own contracts, from an organization or from its personal space
	imtauth::ContractActor actor;
	QString error;
	if (!ReadUserActor(gqlRequest, actor, error)){
		response.errorMessage = error;

		return response;
	}

	constexpr int s_maxPageSize = 100;
	imtauth::UserContractListRequest request;
	request.userId = actor.userId;
	request.productId = actor.productId;
	request.text = input.text.value_or(QString());
	if (input.state){
		request.answer = *input.state == sdlauth::ContractMemberState::Accepted
					? imtauth::ContractAudienceEntry::A_ACCEPTED
					: (*input.state == sdlauth::ContractMemberState::Declined ? imtauth::ContractAudienceEntry::A_DECLINED : imtauth::ContractAudienceEntry::A_PENDING);
	}

	// A page, never all of them; 0 counts only
	request.offset = qMax(0, input.offset.value_or(0));
	request.count = qBound(0, input.count.value_or(50), s_maxPageSize);

	imtauth::UserContractPage page;
	if (!m_contractManagerCompPtr->ListUserContracts(request, page)){
		response.errorMessage = QStringLiteral("The contracts of the user could not be read");

		return response;
	}

	response.contracts.Emplace();
	for (const imtauth::UserContract& userContract : std::as_const(page.contracts)){
		imtauth::IContractInfoUniquePtr contractPtr = m_contractManagerCompPtr->GetContract(userContract.contractId);
		bool isAnswerAsked = false;
		if (!contractPtr.IsValid() || !IsAnswerAsked(*contractPtr, actor.userId, isAnswerAsked)){
			response.errorMessage = QStringLiteral("The contracts of the user could not be read");

			return response;
		}

		response.contracts->push_back(CreateMyContract(*contractPtr, userContract, isAnswerAsked));
	}

	response.totalCount = page.totalCount;
	response.unansweredCount = page.unansweredCount;

	return response;
}


sdlauth::CGetMyContractPayload CContractControllerComp::OnGetMyContract(
			const sdlauth::CGetMyContractGqlRequest& getMyContractRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdlauth::CGetMyContractPayload response;

	const sdlauth::GetMyContractRequestArguments arguments = getMyContractRequest.GetRequestedArguments();
	const QByteArray contractId = arguments.input ? arguments.input->contractId.value_or(QByteArray()) : QByteArray();

	// The terms as the users of the contract read them, without the records of the organization
	imtauth::ContractActor actor;
	imtauth::UserContract userContract;
	QString error;
	imtauth::IContractInfoUniquePtr contractPtr = ReadMyContract(gqlRequest, contractId, actor, userContract, error);
	bool isAnswerAsked = false;
	if (!contractPtr.IsValid() || !IsAnswerAsked(*contractPtr, actor.userId, isAnswerAsked)){
		response.errorMessage = error.isEmpty() ? QStringLiteral("The list of the users of the contract could not be read") : error;

		return response;
	}

	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	const QByteArray languageId = (contextPtr != nullptr) ? contextPtr->GetLanguageId() : QByteArray();
	response.contract = CreateContractData(*contractPtr, languageId, true);
	response.contract->isReadOnly = true;
	if (isAnswerAsked){
		response.contract->memberState = ToMemberState(userContract.answer);
	}

	// A notification opens the contract by its ID alone: the row tells the organization and the answer
	response.myContract = CreateMyContract(*contractPtr, userContract, isAnswerAsked);

	// The user sees what it wrote with its answer, e.g. the reason of a refusal
	if (userContract.answer != imtauth::ContractAudienceEntry::A_PENDING){
		bool isRead = true;
		imtauth::IContractMemberAcceptanceUniquePtr acceptancePtr = m_contractManagerCompPtr->GetMemberAcceptance(contractId, actor.userId, &isRead);
		if (!isRead){
			response.errorMessage = QStringLiteral("The answer of the user could not be read");

			return response;
		}

		if (acceptancePtr.IsValid()){
			response.myContract->answerComment = acceptancePtr->GetComment();
		}
	}

	return response;
}


sdlauth::CContractCommandPayload CContractControllerComp::OnAnswerMyContract(
			const sdlauth::CAnswerMyContractGqlRequest& answerMyContractRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdlauth::CContractCommandPayload response;
	response.success = false;

	const sdlauth::AnswerMyContractRequestArguments arguments = answerMyContractRequest.GetRequestedArguments();
	const sdlauth::CAnswerMyContractInput input = arguments.input ? *arguments.input : sdlauth::CAnswerMyContractInput();
	const QByteArray contractId = input.contractId.value_or(QByteArray());

	// The user answers for itself, in the organization of the contract; the manager checks the rest
	imtauth::ContractActor actor;
	imtauth::UserContract userContract;
	QString error;
	if (!ReadMyContract(gqlRequest, contractId, actor, userContract, error).IsValid()
				|| !m_contractManagerCompPtr->AnswerContract(
							actor,
							contractId,
							input.revision.value_or(0),
							input.isAccepted.value_or(false),
							input.comment.value_or(QString()),
							error)){
		response.errorMessage = error;

		return response;
	}

	response.success = true;
	response.contractId = contractId;
	imtauth::IContractInfoUniquePtr contractPtr = m_contractManagerCompPtr->GetContract(contractId);
	if (contractPtr.IsValid()){
		response.revision = contractPtr->GetRevision();
	}

	return response;
}


// private methods

bool CContractControllerComp::IsAnswerAsked(const imtauth::IContractInfo& contract, const QByteArray& userId, bool& isAsked) const
{
	isAsked = contract.IsPersonalAcceptanceRequired();
	if (imtauth::FindAudienceParty(contract) < 0 || !m_contractAudienceCompPtr.IsValid()){
		return true;
	}

	// An entry of the list may set its own need, else the contract tells it (the same rule as CUserContractProviderComp)
	bool isInList = false;
	int acceptanceRequired = -1;
	if (!m_contractAudienceCompPtr->FindEntry(contract.GetContractId(), userId, isInList, acceptanceRequired)){
		return false;
	}

	if (isInList && acceptanceRequired >= 0){
		isAsked = acceptanceRequired == 1;
	}

	return true;
}


bool CContractControllerComp::ReadUserActor(const ::imtgql::CGqlRequest& gqlRequest, imtauth::ContractActor& actor, QString& errorMessage) const
{
	actor = imtauth::ContractActor();

	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	const imtauth::IUserInfo* userInfoPtr = (contextPtr != nullptr) ? contextPtr->GetUserInfo() : nullptr;
	actor.userId = (contextPtr != nullptr) ? contextPtr->GetUserId() : QByteArray();
	if (actor.userId.isEmpty() || userInfoPtr == nullptr){
		errorMessage = QStringLiteral("Nobody is signed in");

		return false;
	}

	actor.userName = userInfoPtr->GetName();
	actor.productId = imtgql::GetRequestProductId(gqlRequest);

	return true;
}


sdlauth::CMyContract CContractControllerComp::CreateMyContract(
			const imtauth::IContractInfo& contract,
			const imtauth::UserContract& userContract,
			bool isAnswerAsked) const
{
	const sdlauth::CContractListItem item = CreateListItem(contract, userContract.initiatorTenantId);

	sdlauth::CMyContract myContract;
	myContract.id = item.id;
	myContract.number = item.number;
	myContract.name = item.name;
	myContract.typeName = item.typeName;
	myContract.organizationId = userContract.initiatorTenantId;
	myContract.organizationName = userContract.initiatorName;
	myContract.state = item.state;
	myContract.isTerminating = item.isTerminating;
	myContract.isExpiring = item.isExpiring;
	myContract.effectiveStart = item.effectiveStart;
	myContract.periodEnd = item.periodEnd;
	myContract.endedAt = item.endedAt;
	myContract.updatedAt = item.updatedAt;
	myContract.revision = contract.GetRevision();
	myContract.isInAudience = userContract.isInAudience;
	myContract.isAnswerAsked = isAnswerAsked;
	myContract.memberState = ToMemberState(userContract.answer);
	myContract.answeredAt = imtsdl::ToSdlTime(userContract.answeredAt);

	return myContract;
}


imtauth::IContractInfoUniquePtr CContractControllerComp::ReadMyContract(
			const ::imtgql::CGqlRequest& gqlRequest,
			const QByteArray& contractId,
			imtauth::ContractActor& actor,
			imtauth::UserContract& userContract,
			QString& errorMessage) const
{
	if (!ReadUserActor(gqlRequest, actor, errorMessage)){
		return nullptr;
	}

	// One answer for a contract of another user and for none: whether it exists is not told
	errorMessage = QStringLiteral("The contract does not concern the user");
	if (contractId.isEmpty()){
		return nullptr;
	}

	imtauth::UserContractListRequest request;
	request.userId = actor.userId;
	request.productId = actor.productId;
	request.contractId = contractId;
	request.count = 1;

	imtauth::UserContractPage page;
	if (!m_contractManagerCompPtr->ListUserContracts(request, page)){
		errorMessage = QStringLiteral("The contracts of the user could not be read");

		return nullptr;
	}

	if (page.contracts.isEmpty()){
		return nullptr;
	}

	userContract = page.contracts.constFirst();
	actor.tenantId = userContract.initiatorTenantId;

	imtauth::IContractInfoUniquePtr contractPtr = m_contractManagerCompPtr->GetContract(contractId);
	errorMessage = contractPtr.IsValid() ? QString() : QStringLiteral("The contract could not be read");

	return contractPtr;
}


imtauth::IContractInfoUniquePtr CContractControllerComp::ReadAudienceContract(
			const QByteArray& contractId,
			const QByteArray& tenantId,
			const QByteArray& productId,
			QString& errorMessage) const
{
	if (!m_contractAudienceCompPtr.IsValid()){
		errorMessage = QStringLiteral("Contracts with users are not available");

		return nullptr;
	}

	imtauth::IContractInfoUniquePtr contractPtr = ReadPartyContract(contractId, tenantId, productId);
	if (!contractPtr.IsValid() || contractPtr->GetInitiatorTenantId() != tenantId || imtauth::FindAudienceParty(*contractPtr) < 0){
		errorMessage = QStringLiteral("The contract of the organization has no list of users");

		return nullptr;
	}

	return contractPtr;
}


sdlauth::CContractAudienceChangePayload CContractControllerComp::RunAudienceCommand(
			const ::imtgql::CGqlRequest& gqlRequest,
			const QByteArray& tenantId,
			const AudienceCommand& command) const
{
	sdlauth::CContractAudienceChangePayload response;
	response.success = false;

	imtauth::ContractActor actor;
	imtauth::ContractAudienceChange change;
	QString error;
	if (!CheckAccess(gqlRequest, tenantId, s_editContractsPermission, actor, error) || !command(actor, change, error)){
		response.errorMessage = error;

		return response;
	}

	response.success = true;
	response.addedCount = change.addedCount;
	response.alreadyCount = change.alreadyCount;
	response.removedCount = change.removedCount;
	response.notFound = imtsdl::ToElementList(QList<QString>(change.notFound.begin(), change.notFound.end()));

	return response;
}


bool CContractControllerComp::CheckAccess(
			const ::imtgql::CGqlRequest& gqlRequest,
			const QByteArray& tenantId,
			const QByteArray& permission,
			imtauth::ContractActor& actor,
			QString& errorMessage) const
{
	if (tenantId.isEmpty()){
		errorMessage = QStringLiteral("A contract is handled on behalf of an organization");

		return false;
	}

	const bool hasAccess = permission.isEmpty()
				? HasTenantIsolationAccess(*m_tenantManagerCompPtr, m_membershipManagerCompPtr.GetPtr(), gqlRequest, tenantId, errorMessage)
				: HasTenantManageAccess(*m_tenantManagerCompPtr, m_membershipManagerCompPtr.GetPtr(), gqlRequest, tenantId, {permission}, errorMessage);
	if (!hasAccess){
		return false;
	}

	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	actor.tenantId = tenantId;
	actor.userId = (contextPtr != nullptr) ? contextPtr->GetUserId() : QByteArray();
	actor.productId = imtgql::GetRequestProductId(gqlRequest);
	const imtauth::IUserInfo* userInfoPtr = (contextPtr != nullptr) ? contextPtr->GetUserInfo() : nullptr;
	actor.userName = (userInfoPtr != nullptr) ? userInfoPtr->GetName() : QString();

	return true;
}


sdlauth::CContractCommandPayload CContractControllerComp::RunCommand(
			const ::imtgql::CGqlRequest& gqlRequest,
			const QByteArray& tenantId,
			const QByteArray& contractId,
			const QByteArray& permission,
			const ContractCommand& command) const
{
	sdlauth::CContractCommandPayload response;
	response.success = false;

	imtauth::ContractActor actor;
	QString error;
	if (!CheckAccess(gqlRequest, tenantId, permission, actor, error) || !command(actor, error)){
		response.errorMessage = error;

		return response;
	}

	response.success = true;
	if (!contractId.isEmpty()){
		response.contractId = contractId;
		imtauth::IContractInfoUniquePtr contractPtr = m_contractManagerCompPtr->GetContract(contractId);
		if (contractPtr.IsValid()){
			response.revision = contractPtr->GetRevision();
		}
	}

	return response;
}


imtauth::IContractInfoUniquePtr CContractControllerComp::ReadPartyContract(const QByteArray& contractId, const QByteArray& tenantId, const QByteArray& productId) const
{
	imtauth::IContractInfoUniquePtr contractPtr = m_contractManagerCompPtr->GetContract(contractId);
	if (!contractPtr.IsValid() || (!productId.isEmpty() && contractPtr->GetProductId() != productId) || imtauth::FindContractParty(contractPtr->GetParties(), tenantId) < 0){
		return nullptr;
	}

	// The draft is the business of its initiator
	if (!contractPtr->GetSubmittedAt().isValid() && contractPtr->GetInitiatorTenantId() != tenantId){
		return nullptr;
	}

	return contractPtr;
}


bool CContractControllerComp::CheckGroupGranteeAccess(
			const ::imtgql::CGqlRequest& gqlRequest,
			const QByteArray& tenantId,
			const imtauth::IContractInfo& contract,
			const QByteArray& granteeTenantId,
			QString& errorMessage) const
{
	const imtauth::IContractInfo::Parties parties = contract.GetParties();
	const int partyIndex = imtauth::FindContractParty(parties, granteeTenantId);
	if (partyIndex < 0 || parties[partyIndex].kind != imtauth::IContractInfo::PK_GROUP){
		return true;
	}

	return HasTenantManageAccess(*m_tenantManagerCompPtr, m_membershipManagerCompPtr.GetPtr(), gqlRequest, tenantId, {s_changeOrganizationGroupPermission}, errorMessage);
}


bool CContractControllerComp::IsMemberContract(const imtauth::ContractInfoList& memberContracts, const QByteArray& contractId) const
{
	for (const imtauth::IContractInfoSharedPtr& contractPtr : memberContracts){
		if (contractPtr.IsValid() && contractPtr->GetContractId() == contractId){
			return true;
		}
	}

	return false;
}


bool CContractControllerComp::CreateDraft(const sdlauth::CContractDraftInput& input, imtauth::IContractInfo& draft, QString& /*errorMessage*/) const
{
	draft.SetName(input.name.value_or(QString()));
	draft.SetDescription(input.description.value_or(QString()));
	draft.SetTerms(input.terms.value_or(QString()));
	draft.SetTypeId(input.typeId.value_or(QByteArray()));
	draft.SetEffectiveFrom(imtsdl::FromSdlTime(input.effectiveFrom));
	draft.SetTermDays(input.termDays.value_or(0));
	draft.SetValidUntil(imtsdl::FromSdlTime(input.validUntil));
	draft.SetAutoRenew(input.autoRenew.value_or(false));
	draft.SetRenewalPeriodDays(input.renewalPeriodDays.value_or(0));
	draft.SetRenewalNoticeDays(input.renewalNoticeDays.value_or(0));
	draft.SetTerminationNoticeDays(input.terminationNoticeDays.value_or(0));
	if (input.personalAcceptanceRequired){
		draft.SetPersonalAcceptanceRequired(*input.personalAcceptanceRequired);
	}

	if (input.transitionPeriodDays){
		draft.SetTransitionPeriodDays(*input.transitionPeriodDays);
	}

	imtauth::IContractInfo::Parties parties;
	if (input.parties){
		for (const istd::TNullableValue<sdlauth::CContractPartyInput>& item : *input.parties){
			if (!item){
				continue;
			}

			imtauth::IContractInfo::Party party;
			party.tenantId = item->tenantId.value_or(QByteArray());
			party.roleId = item->roleId.value_or(QByteArray());
			party.kind = item->kind ? imtsdl::ConvertEnum<imtauth::IContractInfo::PartyKind>(*item->kind) : imtauth::IContractInfo::PK_ORGANIZATION;
			parties.append(party);
		}
	}

	draft.SetParties(parties);

	imtauth::IContractInfo::Links links;
	if (input.links){
		for (const istd::TNullableValue<sdlauth::CContractLinkInput>& item : *input.links){
			if (!item){
				continue;
			}

			imtauth::IContractInfo::Link link;
			link.linkId = item->linkId.value_or(QByteArray());
			link.tenantAId = item->tenantAId.value_or(QByteArray());
			link.tenantBId = item->tenantBId.value_or(QByteArray());
			link.roleAId = item->roleAId.value_or(QByteArray());
			link.roleBId = item->roleBId.value_or(QByteArray());
			link.validFrom = imtsdl::FromSdlTime(item->validFrom);
			link.validUntil = imtsdl::FromSdlTime(item->validUntil);
			link.isMessagingAllowed = item->isMessagingAllowed.value_or(true);
			link.isSharingAllowed = item->isSharingAllowed.value_or(true);
			links.append(link);
		}
	}

	draft.SetLinks(links);

	imtauth::IContractInfo::References references;
	if (input.references){
		for (const istd::TNullableValue<sdlauth::CContractReferenceInput>& item : *input.references){
			if (!item){
				continue;
			}

			imtauth::IContractInfo::Reference reference;
			reference.contractId = item->contractId.value_or(QByteArray());
			reference.type = item->referenceType ? imtsdl::ConvertEnum<imtauth::IContractInfo::ReferenceType>(*item->referenceType) : imtauth::IContractInfo::RT_RELATED;
			references.append(reference);
		}
	}

	draft.SetReferences(references);

	return true;
}


sdlauth::CContract CContractControllerComp::CreateContractData(const imtauth::IContractInfo& contract, const QByteArray& languageId, bool termsOnly) const
{
	const QDateTime now = QDateTime::currentDateTimeUtc();
	const imtauth::ContractStateInfo stateInfo = imtauth::ComputeContractState(contract, now);

	sdlauth::CContract retVal;
	retVal.id = contract.GetContractId();
	retVal.productId = contract.GetProductId();
	retVal.number = contract.GetNumber();
	retVal.name = contract.GetName();
	retVal.description = contract.GetDescription();
	retVal.terms = contract.GetTerms();
	retVal.typeId = contract.GetTypeId();
	retVal.typeName = contract.GetTypeName();
	retVal.initiatorTenantId = contract.GetInitiatorTenantId();
	retVal.createdByUserId = contract.GetCreatedByUserId();
	retVal.effectiveFrom = imtsdl::ToSdlTime(contract.GetEffectiveFrom());
	retVal.termDays = contract.GetTermDays();
	retVal.validUntil = imtsdl::ToSdlTime(contract.GetValidUntil());
	retVal.autoRenew = contract.IsAutoRenew();
	retVal.renewalPeriodDays = contract.GetRenewalPeriodDays();
	retVal.renewalNoticeDays = contract.GetRenewalNoticeDays();
	retVal.terminationNoticeDays = contract.GetTerminationNoticeDays();
	retVal.personalAcceptanceRequired = contract.IsPersonalAcceptanceRequired();
	retVal.transitionPeriodDays = contract.GetTransitionPeriodDays();
	retVal.isInternal = imtauth::IsInternalContract(contract);

	retVal.parties.Emplace();
	for (const imtauth::IContractInfo::Party& party : contract.GetParties()){
		sdlauth::CContractParty partyData;
		partyData.tenantId = party.tenantId;
		partyData.tenantName = party.tenantName;
		partyData.kind = imtsdl::ConvertEnum<sdlauth::ContractPartyKind>(party.kind);
		partyData.roleId = party.roleId;
		partyData.roleName = GetRoleName(party.roleId, party.roleName, languageId);
		partyData.channel = imtsdl::ConvertEnum<sdlauth::ContractPartyChannel>(party.channel);
		partyData.state = imtsdl::ConvertEnum<sdlauth::ContractPartyState>(party.state);
		partyData.stateComment = party.stateComment;
		partyData.stateChangedAt = imtsdl::ToSdlTime(party.stateChangedAt);
		partyData.withdrawAt = imtsdl::ToSdlTime(party.withdrawAt);
		partyData.withdrawReason = party.withdrawReason;
		partyData.nonRenewalNoticeAt = imtsdl::ToSdlTime(party.nonRenewalNoticeAt);
		partyData.isBound = imtauth::IsPartyBoundAt(contract, party, now);
		partyData.signatures.Emplace();
		for (const imtauth::IContractInfo::Signature& signature : party.signatures){
			sdlauth::CContractSignature signatureData;
			signatureData.userId = signature.userId;
			signatureData.userName = signature.userName;
			signatureData.position = signature.position;
			signatureData.signedAt = imtsdl::ToSdlTime(signature.signedAt);
			signatureData.revision = signature.revision;
			signatureData.contentHash = QString::fromUtf8(signature.contentHash);
			partyData.signatures->push_back(signatureData);
		}

		retVal.parties->push_back(partyData);
	}

	retVal.links.Emplace();
	for (const imtauth::IContractInfo::Link& link : contract.GetLinks()){
		sdlauth::CContractLink linkData;
		linkData.linkId = link.linkId;
		linkData.tenantAId = link.tenantAId;
		linkData.tenantBId = link.tenantBId;
		linkData.roleAId = link.roleAId;
		linkData.roleAName = GetRoleName(link.roleAId, link.roleAName, languageId);
		linkData.roleBId = link.roleBId;
		linkData.roleBName = GetRoleName(link.roleBId, link.roleBName, languageId);
		linkData.validFrom = imtsdl::ToSdlTime(link.validFrom);
		linkData.validUntil = imtsdl::ToSdlTime(link.validUntil);
		linkData.isMessagingAllowed = link.isMessagingAllowed;
		linkData.isSharingAllowed = link.isSharingAllowed;
		linkData.isInForce = imtauth::IsLinkInForce(contract, link, now);
		retVal.links->push_back(linkData);
	}

	retVal.allocations.Emplace();
	QHash<QByteArray, QString> templateNames;
	for (const imtauth::IContractInfo::Allocation& allocation : contract.GetAllocations()){
		sdlauth::CContractAllocation allocationData;
		allocationData.allocationId = allocation.allocationId;
		allocationData.linkId = allocation.linkId;
		allocationData.grantorTenantId = allocation.grantorTenantId;
		allocationData.granteeTenantId = allocation.granteeTenantId;
		allocationData.templateRoleId = allocation.templateRoleId;
		if (!allocation.templateRoleId.isEmpty()){
			auto nameIter = templateNames.constFind(allocation.templateRoleId);
			if (nameIter == templateNames.constEnd()){
				imtauth::IPartyRoleInfoUniquePtr rolePtr = m_roleCatalogCompPtr->GetRole(allocation.templateRoleId);
				nameIter = templateNames.insert(allocation.templateRoleId, rolePtr.IsValid() ? rolePtr->GetName() : QString());
			}

			allocationData.templateRoleName = *nameIter;
		}

		allocationData.permissionIds = imtsdl::ToElementList(allocation.permissionIds);
		allocationData.validFrom = imtsdl::ToSdlTime(allocation.validFrom);
		allocationData.validUntil = imtsdl::ToSdlTime(allocation.validUntil);
		allocationData.comment = allocation.comment;
		allocationData.isInForce = imtauth::IsAllocationInForce(contract, allocation, now);
		retVal.allocations->push_back(allocationData);
	}

	retVal.references.Emplace();
	for (const imtauth::IContractInfo::Reference& reference : contract.GetReferences()){
		sdlauth::CContractReference referenceData;
		referenceData.contractId = reference.contractId;
		referenceData.referenceType = imtsdl::ConvertEnum<sdlauth::ContractReferenceType>(reference.type);
		referenceData.contractNumber = reference.contractNumber;
		referenceData.contractName = reference.contractName;
		retVal.references->push_back(referenceData);
	}

	retVal.attachments.Emplace();
	for (const imtauth::IContractInfo::Attachment& attachment : contract.GetAttachments()){
		if (termsOnly && (attachment.isReplaced || !imtauth::IsTermsAttachment(contract, attachment))){
			continue;
		}

		sdlauth::CContractAttachment attachmentData;
		attachmentData.attachmentId = attachment.attachmentId;
		attachmentData.fileName = attachment.fileName;
		attachmentData.mimeType = attachment.mimeType;
		attachmentData.fileSize = int(attachment.size);
		attachmentData.contentHash = QString::fromUtf8(attachment.contentHash);
		attachmentData.addedByTenantId = attachment.addedByTenantId;
		attachmentData.addedByUserId = attachment.addedByUserId;
		attachmentData.addedAt = imtsdl::ToSdlTime(attachment.addedAt);
		attachmentData.replacesAttachmentId = attachment.replacesAttachmentId;
		attachmentData.isReplaced = attachment.isReplaced;
		attachmentData.isInternal = false;
		retVal.attachments->push_back(attachmentData);
	}

	retVal.roleSlots.Emplace();
	for (const imtauth::IContractInfo::RoleSlot& slot : contract.GetRoleSlots()){
		sdlauth::CContractRoleSlot slotData;
		slotData.roleId = slot.roleId;
		slotData.minCount = slot.minCount;
		slotData.maxCount = slot.maxCount;
		retVal.roleSlots->push_back(slotData);
	}

	retVal.revision = contract.GetRevision();
	retVal.contentHash = QString::fromUtf8(contract.GetContentHash());
	retVal.submittedAt = imtsdl::ToSdlTime(contract.GetSubmittedAt());
	retVal.cancelledAt = imtsdl::ToSdlTime(contract.GetCancelledAt());
	retVal.signedAt = imtsdl::ToSdlTime(contract.GetSignedAt());
	retVal.terminatedAt = imtsdl::ToSdlTime(contract.GetTerminatedAt());
	retVal.terminationReason = contract.GetTerminationReason();

	retVal.supersededBy = contract.GetSupersededBy();
	retVal.supersededAt = imtsdl::ToSdlTime(contract.GetSupersededAt());
	retVal.createdAt = imtsdl::ToSdlTime(contract.GetCreatedAt());
	retVal.updatedAt = imtsdl::ToSdlTime(contract.GetUpdatedAt());

	retVal.state = imtsdl::ConvertEnum<sdlauth::ContractState>(stateInfo.state);
	retVal.isChangesRequested = (stateInfo.flags & imtauth::CSF_CHANGES_REQUESTED) != 0;
	retVal.isTerminating = (stateInfo.flags & imtauth::CSF_TERMINATING) != 0;
	retVal.isExpiring = (stateInfo.flags & imtauth::CSF_EXPIRING) != 0;
	retVal.effectiveStart = imtsdl::ToSdlTime(stateInfo.effectiveStart);
	retVal.periodEnd = imtsdl::ToSdlTime(stateInfo.periodEnd);
	retVal.endsAt = imtsdl::ToSdlTime(stateInfo.endsAt);
	retVal.endedAt = imtsdl::ToSdlTime(stateInfo.endedAt);

	return retVal;
}


sdlauth::CContractListItem CContractControllerComp::CreateListItem(const imtauth::IContractInfo& contract, const QByteArray& tenantId) const
{
	const imtauth::ContractStateInfo stateInfo = imtauth::ComputeContractState(contract, QDateTime::currentDateTimeUtc());
	const imtauth::IContractInfo::Parties parties = contract.GetParties();

	sdlauth::CContractListItem retVal;
	retVal.id = contract.GetContractId();
	retVal.productId = contract.GetProductId();
	retVal.number = contract.GetNumber();
	retVal.name = contract.GetName();
	retVal.typeName = contract.GetTypeName();
	retVal.initiatorTenantId = contract.GetInitiatorTenantId();
	retVal.state = imtsdl::ConvertEnum<sdlauth::ContractState>(stateInfo.state);
	retVal.isChangesRequested = (stateInfo.flags & imtauth::CSF_CHANGES_REQUESTED) != 0;
	retVal.isTerminating = (stateInfo.flags & imtauth::CSF_TERMINATING) != 0;
	retVal.isExpiring = (stateInfo.flags & imtauth::CSF_EXPIRING) != 0;
	retVal.effectiveStart = imtsdl::ToSdlTime(stateInfo.effectiveStart);
	retVal.periodEnd = imtsdl::ToSdlTime(stateInfo.periodEnd);
	retVal.endedAt = imtsdl::ToSdlTime(stateInfo.endedAt);
	retVal.updatedAt = imtsdl::ToSdlTime(contract.GetUpdatedAt());
	retVal.isInternal = imtauth::IsInternalContract(contract);

	QStringList partyNames;
	for (const imtauth::IContractInfo::Party& party : parties){
		if (party.tenantId != tenantId){
			partyNames.append(party.tenantName);
		}
	}

	retVal.partyNames = imtsdl::ToElementList(QList<QString>(partyNames));

	const int partyIndex = imtauth::FindContractParty(parties, tenantId);
	bool isMyTurn = false;
	if (partyIndex >= 0){
		const imtauth::IContractInfo::Party& party = parties[partyIndex];
		retVal.partyState = imtsdl::ConvertEnum<sdlauth::ContractPartyState>(party.state);

		const bool isNegotiated = stateInfo.state == imtauth::CS_NEGOTIATION || stateInfo.state == imtauth::CS_SIGNING;
		isMyTurn = isNegotiated && (party.state == imtauth::IContractInfo::PS_REVIEWING || party.state == imtauth::IContractInfo::PS_APPROVED);
	}

	retVal.isMyTurnToSign = isMyTurn;

	return retVal;
}


CContractControllerComp::AllocationTargetFilter CContractControllerComp::ReadTargetFilter(const istd::TNullableValue<sdlauth::CContractAllocationTargetFilter>& input)
{
	AllocationTargetFilter retVal;
	if (input){
		retVal.text = input->text.value_or(QString()).trimmed();
		retVal.onlyNotGiven = input->onlyNotGiven.value_or(false);
	}

	return retVal;
}


bool CContractControllerComp::CollectAllocationTargets(
			const imtauth::ContractActor& actor,
			const QByteArray& templateRoleId,
			const AllocationTargetFilter& filter,
			const QByteArray& languageId,
			QList<AllocationTargetRow>& rows,
			QString& errorMessage) const
{
	rows.clear();

	bool isRead = false;
	// Only a contract that did not end can give permissions: the ended ones of the years before are not read
	const imtauth::ContractInfoList contracts = m_contractManagerCompPtr->GetUnendedContractsOfParty(actor.tenantId, actor.productId, &isRead);
	if (!isRead){
		errorMessage = QStringLiteral("The contracts of the organization could not be read");

		return false;
	}

	const QDateTime now = QDateTime::currentDateTimeUtc();
	// Many subscribers share a few roles: each name is read once
	QHash<QByteArray, QString> roleNames;
	for (const imtauth::IContractInfoSharedPtr& contractPtr : contracts){
		if (!contractPtr.IsValid() || contractPtr->GetProductId() != actor.productId || !imtauth::CanPartyGiveAllocations(*contractPtr, actor.tenantId, now)){
			continue;
		}

		// The draft is the business of its initiator
		if (!contractPtr->GetSubmittedAt().isValid() && contractPtr->GetInitiatorTenantId() != actor.tenantId){
			continue;
		}

		const imtauth::IContractInfo::Parties parties = contractPtr->GetParties();
		const imtauth::IContractInfo::Allocations allocations = contractPtr->GetAllocations();
		const int state = imtauth::ComputeContractState(*contractPtr, now).state;
		QByteArrayList granteeTenantIds;
		for (const imtauth::IContractInfo::Link& link : contractPtr->GetLinks()){
			const bool isA = link.tenantAId == actor.tenantId;
			if (!isA && link.tenantBId != actor.tenantId){
				continue;
			}

			const QByteArray granteeTenantId = isA ? link.tenantBId : link.tenantAId;
			const int granteeIndex = imtauth::FindContractParty(parties, granteeTenantId);
			if (granteeIndex < 0 || granteeTenantIds.contains(granteeTenantId)){
				continue;
			}

			// The template of a role is given to a party in this role only
			const QByteArrayList granteeRoleIds = imtauth::GetLinkedPartyRoleIds(parties, link, actor.tenantId);
			if (!templateRoleId.isEmpty() && !granteeRoleIds.contains(templateRoleId)){
				continue;
			}

			granteeTenantIds.append(granteeTenantId);

			AllocationTargetRow row;
			row.granteeRoleId = templateRoleId.isEmpty() ? granteeRoleIds.value(0) : templateRoleId;
			row.isGiven = !templateRoleId.isEmpty() && imtauth::FindTemplateAllocation(allocations, actor.tenantId, granteeTenantId, templateRoleId) >= 0;
			if (filter.onlyNotGiven && row.isGiven){
				continue;
			}

			auto nameIter = roleNames.constFind(row.granteeRoleId);
			if (nameIter == roleNames.constEnd()){
				const QByteArray linkRoleId = isA ? link.roleBId : link.roleAId;
				const QString storedName = row.granteeRoleId == linkRoleId ? (isA ? link.roleBName : link.roleAName) : parties[granteeIndex].roleName;
				nameIter = roleNames.insert(row.granteeRoleId, GetRoleName(row.granteeRoleId, storedName, languageId));
			}

			row.contractId = contractPtr->GetContractId();
			row.number = contractPtr->GetNumber();
			row.name = contractPtr->GetName();
			row.state = state;
			row.granteeTenantId = granteeTenantId;
			row.granteeName = parties[granteeIndex].tenantName;
			row.granteeRoleName = *nameIter;
			if (!filter.text.isEmpty()
						&& !row.number.contains(filter.text, Qt::CaseInsensitive)
						&& !row.name.contains(filter.text, Qt::CaseInsensitive)
						&& !row.granteeName.contains(filter.text, Qt::CaseInsensitive)
						&& !row.granteeRoleName.contains(filter.text, Qt::CaseInsensitive)){
				continue;
			}

			rows.append(row);
		}
	}

	std::sort(rows.begin(), rows.end(), [](const AllocationTargetRow& first, const AllocationTargetRow& second){
		if (first.number != second.number){
			return first.number < second.number;
		}

		return first.granteeName.localeAwareCompare(second.granteeName) < 0;
	});

	return true;
}


QString CContractControllerComp::GetRoleName(const QByteArray& roleId, const QString& storedName, const QByteArray& languageId) const
{
	// The names of the system roles are texts of the .acc files
	if (roleId.isEmpty() || !m_translationManagerCompPtr.IsValid()){
		return storedName;
	}

	imtauth::IPartyRoleInfoUniquePtr rolePtr = m_roleCatalogCompPtr->GetRole(roleId);
	if (!rolePtr.IsValid() || !rolePtr->GetOwnerTenantId().isEmpty()){
		return storedName;
	}

	return imtbase::TranslateAttributeText(m_translationManagerCompPtr.GetPtr(), rolePtr->GetName(), languageId);
}


} // namespace imtauthgql


