// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CContractControllerComp.h>


// Qt includes
#include <QtCore/QCryptographicHash>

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

QByteArray ReadProductScope(const imtgql::CGqlRequest& request, const QByteArray& productId)
{
	return productId == QByteArrayLiteral("Puma") && IsSuperuserRequest(request) ? QByteArray() : productId;
}


sdlauth::ContractMemberState ToMemberState(imtauth::ContractMemberAnswer answer, bool isInTransition)
{
	if (answer == imtauth::CMA_ACCEPTED){
		return sdlauth::ContractMemberState::Accepted;
	}

	if (answer == imtauth::CMA_DECLINED){
		return sdlauth::ContractMemberState::Declined;
	}

	return isInTransition ? sdlauth::ContractMemberState::Transition : sdlauth::ContractMemberState::Pending;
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

	imtauth::ContractActor actor;
	QString accessError;
	if (!CheckAccess(gqlRequest, tenantId, s_viewContractsPermission, actor, accessError)){
		response.errorMessage = accessError;

		return response;
	}

	bool isRead = false;
	const imtauth::ContractInfoList contracts = m_contractManagerCompPtr->GetContractsOfParty(tenantId, ReadProductScope(gqlRequest, actor.productId), &isRead);
	if (!isRead){
		response.errorMessage = QStringLiteral("The contracts of the organization could not be read");

		return response;
	}

	response.contracts.Emplace();
	for (const imtauth::IContractInfoSharedPtr& contractPtr : contracts){
		sdlauth::CContractListItem item = CreateListItem(*contractPtr, tenantId);
		item.isReadOnly = contractPtr->GetProductId() != actor.productId;
		response.contracts->push_back(item);
	}

	if (!actor.productId.isEmpty()){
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
	response.contract = CreateContractData(*contractPtr, languageId);
	response.contract->isReadOnly = !isManager || contractPtr->GetProductId() != actor.productId;
	// A contract without the personal acceptance asks the user nothing
	if (isMember && contractPtr->IsPersonalAcceptanceRequired()){
		imtauth::ContractMemberAnswer answer = imtauth::CMA_PENDING;
		bool isInTransition = false;
		if (!ReadMemberState(*contractPtr, actor.userId, answer, isInTransition)){
			response.errorMessage = QStringLiteral("The answer of the user could not be read");

			return response;
		}

		response.contract->memberState = ToMemberState(answer, isInTransition);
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

	bool isRead = false;
	const imtauth::ContractEventInfoList events = m_contractManagerCompPtr->GetEvents(contractId, tenantId, &isRead);
	if (!isRead){
		response.errorMessage = QStringLiteral("The journal of the contract could not be read");

		return response;
	}

	response.events.Emplace();
	for (const imtauth::IContractEventInfoSharedPtr& eventPtr : events){
		sdlauth::CContractEvent eventData;
		eventData.id = eventPtr->GetEventId();
		eventData.eventType = imtsdl::ConvertEnum<sdlauth::ContractEventType>(eventPtr->GetEventType());
		eventData.tenantId = eventPtr->GetTenantId();
		imtauth::ITenantInfoUniquePtr tenantPtr = eventPtr->GetTenantId().isEmpty() ? nullptr : m_tenantManagerCompPtr->GetTenant(eventPtr->GetTenantId());
		eventData.tenantName = tenantPtr.IsValid() ? tenantPtr->GetTenantName() : QString();
		eventData.userId = eventPtr->GetUserId();
		eventData.userName = eventPtr->GetUserName();
		eventData.time = imtsdl::ToSdlTime(eventPtr->GetTime());
		eventData.revision = eventPtr->GetRevision();
		eventData.comment = eventPtr->GetComment();
		if (!eventPtr->GetPeerTenantId().isEmpty()){
			imtauth::ITenantInfoUniquePtr peerTenantPtr = m_tenantManagerCompPtr->GetTenant(eventPtr->GetPeerTenantId());
			eventData.peerTenantId = eventPtr->GetPeerTenantId();
			eventData.peerTenantName = peerTenantPtr.IsValid() ? peerTenantPtr->GetTenantName() : QString();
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
	if (!CheckAccess(gqlRequest, tenantId, s_viewContractsPermission, actor, accessError)){
		response.errorMessage = accessError;

		return response;
	}

	imtauth::IContractInfoUniquePtr contractPtr = ReadPartyContract(contractId, tenantId, ReadProductScope(gqlRequest, actor.productId));
	if (!contractPtr.IsValid()){
		response.errorMessage = QStringLiteral("The organization is not a party of the contract");

		return response;
	}

	// A shared attachment of the contract, or an internal one of the organization
	bool isKnown = imtauth::FindContractAttachment(contractPtr->GetAttachments(), attachmentId) >= 0;
	if (!isKnown){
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
		sdlauth::CRelatedTenant relatedData;
		relatedData.tenantId = relatedTenant.tenantId;
		relatedData.tenantName = relatedTenant.tenantName;
		relatedData.isEffective = relatedTenant.isEffective;
		relatedData.relatedContractIds = imtsdl::ToElementList(relatedTenant.relatedContractIds);
		relatedData.sharingContractIds = imtsdl::ToElementList(relatedTenant.sharingContractIds);
		relatedData.sharingContracts.Emplace();
		for (const imtauth::ContractTitle& title : relatedTenant.sharingContracts){
			sdlauth::CContractTitle titleData;
			titleData.contractId = title.contractId;
			titleData.number = title.number;
			titleData.name = title.name;
			relatedData.sharingContracts->push_back(titleData);
		}
		relatedData.sharingDistributions.Emplace();
		for (const imtauth::ContractShareDistribution& distribution : relatedTenant.sharingDistributions){
			sdlauth::CContractShareDistribution distributionData;
			distributionData.contractId = distribution.contractId;
			distributionData.distributionMode = imtauth::DistributionModeToString(distribution.distributionMode);
			distributionData.groupIds = imtsdl::ToElementList(distribution.groupIds);
			relatedData.sharingDistributions->push_back(distributionData);
		}
		relatedData.relatedSince = imtsdl::ToSdlTime(relatedTenant.relatedSince);
		response.relatedTenants->push_back(relatedData);
	}

	return response;
}


sdlauth::CGetContractPartyCandidatesPayload CContractControllerComp::OnGetContractPartyCandidates(
			const sdlauth::CGetContractPartyCandidatesGqlRequest& getContractPartyCandidatesRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdlauth::CGetContractPartyCandidatesPayload response;

	const sdlauth::GetContractPartyCandidatesRequestArguments arguments = getContractPartyCandidatesRequest.GetRequestedArguments();
	const QByteArray tenantId = arguments.input ? arguments.input->tenantId.value_or(QByteArray()) : QByteArray();

	imtauth::ContractActor actor;
	QString accessError;
	if (!CheckAccess(gqlRequest, tenantId, s_editContractsPermission, actor, accessError)){
		response.errorMessage = accessError;

		return response;
	}

	QList<QPair<QByteArray, sdlauth::ContractPartyChannel>> candidates;
	auto addCandidate = [&candidates, &tenantId](const QByteArray& candidateId, sdlauth::ContractPartyChannel channel){
		if (candidateId.isEmpty() || candidateId == tenantId){
			return;
		}

		for (const QPair<QByteArray, sdlauth::ContractPartyChannel>& candidate : std::as_const(candidates)){
			if (candidate.first == candidateId){
				return;
			}
		}

		candidates.append(qMakePair(candidateId, channel));
	};

	for (const QByteArray& connectionId : m_connectionManagerCompPtr->GetConnectionIds(tenantId)){
		imtauth::ITenantConnectionInfoUniquePtr connectionPtr = m_connectionManagerCompPtr->GetConnection(connectionId);
		if (connectionPtr.IsValid()){
			addCandidate((connectionPtr->GetTenantAId() == tenantId) ? connectionPtr->GetTenantBId() : connectionPtr->GetTenantAId(), sdlauth::ContractPartyChannel::AddressBook);
		}
	}

	const QDateTime now = QDateTime::currentDateTimeUtc();
	for (const imtauth::IContractInfoSharedPtr& contractPtr : m_contractManagerCompPtr->GetContractsOfParty(tenantId, actor.productId)){
		const imtauth::ContractState state = imtauth::ComputeContractState(*contractPtr, now).state;
		if (state == imtauth::CS_SIGNED || state == imtauth::CS_ACTIVE){
			for (const QByteArray& partyId : imtauth::GetContractPartyTenantIds(*contractPtr)){
				addCandidate(partyId, sdlauth::ContractPartyChannel::CoParty);
			}
		}
	}

	response.candidates.Emplace();
	for (const QPair<QByteArray, sdlauth::ContractPartyChannel>& candidate : std::as_const(candidates)){
		imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(candidate.first);
		if (!tenantPtr.IsValid() || !tenantPtr->IsActive()){
			continue;
		}

		sdlauth::CContractPartyCandidate candidateData;
		candidateData.tenantId = candidate.first;
		candidateData.tenantName = tenantPtr->GetTenantName();
		candidateData.channel = candidate.second;
		response.candidates->push_back(candidateData);
	}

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

	imtauth::ContractMembers members;
	bool isRead = false;
	const imtauth::ContractMemberAcceptanceList acceptances = m_contractManagerCompPtr->GetMemberAcceptances(contractId, &isRead);
	imtauth::ContractInfoList supersededContracts;
	if (!isRead || !m_contractManagerCompPtr->GetContractMembers(contractId, members)
				|| !imtauth::ReadSupersededContracts(*m_contractManagerCompPtr, *contractPtr, supersededContracts)){
		response.errorMessage = QStringLiteral("The users of the groups could not be read");

		return response;
	}

	QHash<QByteArray, imtauth::IContractMemberAcceptanceSharedPtr> answers;
	for (const imtauth::IContractMemberAcceptanceSharedPtr& acceptancePtr : acceptances){
		if (acceptancePtr.IsValid()){
			answers.insert(acceptancePtr->GetUserId(), acceptancePtr);
		}
	}

	QHash<QByteArray, QString> groupNames;
	for (const imtauth::IContractInfo::Party& party : contractPtr->GetParties()){
		if (party.kind == imtauth::IContractInfo::PK_GROUP){
			groupNames.insert(party.tenantId, party.tenantName);
		}
	}

	const QDateTime now = QDateTime::currentDateTimeUtc();
	const bool hasState = bool(input.state);
	int acceptedCount = 0;
	QList<sdlauth::CContractMember> rows;
	for (const imtauth::ContractMember& member : std::as_const(members)){
		const imtauth::IContractMemberAcceptanceSharedPtr acceptancePtr = answers.value(member.userId);
		const imtauth::ContractMemberAnswer answer = !acceptancePtr.IsValid()
					? imtauth::CMA_PENDING
					: (acceptancePtr->IsAccepted() ? imtauth::CMA_ACCEPTED : imtauth::CMA_DECLINED);
		bool isInTransition = false;
		if (answer == imtauth::CMA_PENDING && !supersededContracts.isEmpty()){
			imtauth::SupersededMemberContracts superseded;
			if (!imtauth::ReadSupersededMemberAnswers(*m_contractManagerCompPtr, supersededContracts, member.userId, superseded)){
				response.errorMessage = QStringLiteral("The answers of the users could not be read");

				return response;
			}

			isInTransition = imtauth::IsMemberInTransition(*contractPtr, answer, superseded, now);
		}

		acceptedCount += answer == imtauth::CMA_ACCEPTED ? 1 : 0;
		const sdlauth::ContractMemberState state = ToMemberState(answer, isInTransition);
		if (hasState && state != *input.state){
			continue;
		}

		sdlauth::CContractMember memberData;
		memberData.userId = member.userId;
		memberData.userName = member.userName;
		memberData.groupIds = imtsdl::ToElementList(member.groupIds);
		QList<QString> memberGroupNames;
		for (const QByteArray& groupId : member.groupIds){
			memberGroupNames.append(groupNames.value(groupId));
		}

		memberData.groupNames = imtsdl::ToElementList(memberGroupNames);
		memberData.state = state;
		if (acceptancePtr.IsValid()){
			memberData.answeredAt = imtsdl::ToSdlTime(acceptancePtr->GetAnsweredAt());
			memberData.comment = acceptancePtr->GetComment();
		}

		rows.append(memberData);
	}

	response.totalCount = int(rows.size());
	response.memberCount = int(members.size());
	response.acceptedCount = acceptedCount;

	const int offset = qMax(0, input.offset.value_or(0));
	const int count = input.count.value_or(0) > 0 ? *input.count : int(rows.size());
	response.members.Emplace();
	for (int i = offset; i < rows.size() && i < offset + count; ++i){
		response.members->push_back(rows[i]);
	}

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
		if (contractPtr->IsPersonalAcceptanceRequired()){
			imtauth::ContractMemberAnswer answer = imtauth::CMA_PENDING;
			bool isInTransition = false;
			if (!ReadMemberState(*contractPtr, actor.userId, answer, isInTransition)){
				response.errorMessage = QStringLiteral("The answers of the user could not be read");

				return response;
			}

			item.memberState = ToMemberState(answer, isInTransition);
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


// private methods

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


bool CContractControllerComp::ReadMemberState(const imtauth::IContractInfo& contract, const QByteArray& userId, imtauth::ContractMemberAnswer& answer, bool& isInTransition) const
{
	isInTransition = false;
	if (!imtauth::ReadMemberAnswer(*m_contractManagerCompPtr, contract.GetContractId(), userId, answer)){
		return false;
	}

	if (answer != imtauth::CMA_PENDING || !contract.IsPersonalAcceptanceRequired()){
		return true;
	}

	imtauth::ContractInfoList supersededContracts;
	imtauth::SupersededMemberContracts superseded;
	if (!imtauth::ReadSupersededContracts(*m_contractManagerCompPtr, contract, supersededContracts)
				|| !imtauth::ReadSupersededMemberAnswers(*m_contractManagerCompPtr, supersededContracts, userId, superseded)){
		return false;
	}

	isInTransition = imtauth::IsMemberInTransition(contract, answer, superseded, QDateTime::currentDateTimeUtc());

	return true;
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


sdlauth::CContract CContractControllerComp::CreateContractData(const imtauth::IContractInfo& contract, const QByteArray& languageId) const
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
	const imtauth::ContractInfoList contracts = m_contractManagerCompPtr->GetContractsOfParty(actor.tenantId, actor.productId, &isRead);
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


