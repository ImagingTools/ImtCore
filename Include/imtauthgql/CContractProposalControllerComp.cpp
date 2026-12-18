// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CContractProposalControllerComp.h>


// ImtCore includes
#include <imtauth/IUserInfo.h>
#include <imtauthgql/TenantAccess.h>
#include <imtauthgql/TenantNotifications.h>
#include <imtgql/IGqlContext.h>
#include <imtgql/imtgql.h>
#include <imtsdl/imtsdl.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/ContractProposals.h>


namespace imtauthgql
{


namespace sdlauth = sdl::V1_0::imtauth;


namespace
{


/// A portion of a list, never all of it
constexpr int s_defaultPageSize = 50;
constexpr int s_maxPageSize = 100;

/// The proposals a user may have pending: they are not a way to spam the organizations
constexpr int s_maxPendingProposalsOfUser = 20;
constexpr int s_maxNameLength = 200;
constexpr int s_maxTermsLength = 20000;
constexpr int s_maxMessageLength = 1000;

/// One answer for a proposal of another side and for none: whether it exists is not told
const QString s_notConcerned = QStringLiteral("The proposal does not concern you");


QByteArray ProposalNotificationKey(const QByteArray& proposalId)
{
	return QByteArrayLiteral("contract-proposal:") + proposalId;
}


int PageSize(int count)
{
	return qBound(0, count, s_maxPageSize);
}


sdlauth::ContractProposalStatus ToStatus(imtauth::UserContractProposal::Status status)
{
	switch (status){
	case imtauth::UserContractProposal::S_ACCEPTED:
		return sdlauth::ContractProposalStatus::Accepted;
	case imtauth::UserContractProposal::S_DECLINED:
		return sdlauth::ContractProposalStatus::Declined;
	case imtauth::UserContractProposal::S_WITHDRAWN:
		return sdlauth::ContractProposalStatus::Withdrawn;
	default:
		return sdlauth::ContractProposalStatus::Pending;
	}
}


sdlauth::CContractProposal CreateItem(const imtauth::UserContractProposal& proposal)
{
	sdlauth::CContractProposal retVal;
	retVal.id = proposal.proposalId;
	retVal.tenantId = proposal.tenantId;
	retVal.tenantName = proposal.tenantName;
	retVal.userId = proposal.userId;
	retVal.userName = proposal.userName;
	retVal.name = proposal.name;
	retVal.terms = proposal.terms;
	retVal.message = proposal.message;
	retVal.status = ToStatus(proposal.status);
	retVal.contractId = proposal.contractId;
	retVal.reason = proposal.reason;
	retVal.createdAt = imtsdl::ToSdlTime(proposal.createdAt);
	retVal.respondedAt = imtsdl::ToSdlTime(proposal.respondedAt);

	return retVal;
}


sdlauth::CGetContractProposalsPayload CreateListPayload(const imtauth::UserContractProposalPage& page)
{
	sdlauth::CGetContractProposalsPayload retVal;
	retVal.proposals.Emplace();
	for (const imtauth::UserContractProposal& proposal : page.proposals){
		retVal.proposals->push_back(CreateItem(proposal));
	}

	retVal.totalCount = page.totalCount;

	return retVal;
}


sdlauth::CContractProposalCommandPayload Refused(const QString& reason)
{
	sdlauth::CContractProposalCommandPayload retVal;
	retVal.success = false;
	retVal.errorMessage = reason;

	return retVal;
}


} // anonymous namespace


// reimplemented (sdl::V1_0::imtauth::CContractProposalsGqlHandlerCompBase)

sdlauth::CGetContractProposalsPayload CContractProposalControllerComp::OnGetMyContractProposals(
			const sdlauth::CGetMyContractProposalsGqlRequest& getMyContractProposalsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::GetMyContractProposalsRequestArguments arguments = getMyContractProposalsRequest.GetRequestedArguments();
	const sdlauth::CGetMyContractProposalsInput input = arguments.input ? *arguments.input : sdlauth::CGetMyContractProposalsInput();

	sdlauth::CGetContractProposalsPayload response;
	QByteArray userId;
	QString error;
	if (!ReadUser(gqlRequest, userId, error)){
		response.errorMessage = error;

		return response;
	}

	imtauth::UserContractProposalListRequest request;
	request.userId = userId;
	request.productId = imtgql::GetRequestProductId(gqlRequest);
	request.isPendingOnly = input.pendingOnly.value_or(false);
	request.text = input.text.value_or(QString());
	request.offset = qMax(0, input.offset.value_or(0));
	request.count = PageSize(input.count.value_or(s_defaultPageSize));

	imtauth::UserContractProposalPage page;
	if (!m_proposalsCompPtr->ListProposals(request, page)){
		response.errorMessage = QStringLiteral("The proposals could not be read");

		return response;
	}

	return CreateListPayload(page);
}


sdlauth::CGetContractProposalsPayload CContractProposalControllerComp::OnGetContractProposals(
			const sdlauth::CGetContractProposalsGqlRequest& getContractProposalsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::GetContractProposalsRequestArguments arguments = getContractProposalsRequest.GetRequestedArguments();
	const sdlauth::CGetContractProposalsInput input = arguments.input ? *arguments.input : sdlauth::CGetContractProposalsInput();

	sdlauth::CGetContractProposalsPayload response;
	imtauth::ContractActor actor;
	QString error;
	if (!CheckAccess(gqlRequest, input.tenantId.value_or(QByteArray()), s_viewContractsPermission, actor, error)){
		response.errorMessage = error;

		return response;
	}

	imtauth::UserContractProposalListRequest request;
	request.tenantId = actor.tenantId;
	request.productId = actor.productId;
	request.isPendingOnly = input.pendingOnly.value_or(false);
	request.text = input.text.value_or(QString());
	request.offset = qMax(0, input.offset.value_or(0));
	request.count = PageSize(input.count.value_or(s_defaultPageSize));

	imtauth::UserContractProposalPage page;
	if (!m_proposalsCompPtr->ListProposals(request, page)){
		response.errorMessage = QStringLiteral("The proposals could not be read");

		return response;
	}

	return CreateListPayload(page);
}


sdlauth::CGetContractProposalPayload CContractProposalControllerComp::OnGetContractProposal(
			const sdlauth::CGetContractProposalGqlRequest& getContractProposalRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::GetContractProposalRequestArguments arguments = getContractProposalRequest.GetRequestedArguments();
	const sdlauth::CGetContractProposalInput input = arguments.input ? *arguments.input : sdlauth::CGetContractProposalInput();
	const QByteArray tenantId = input.tenantId.value_or(QByteArray());

	sdlauth::CGetContractProposalPayload response;
	QString error;

	// The organization reads the proposals it got, the user its own ones
	QByteArray userId;
	QByteArray productId;
	if (!tenantId.isEmpty()){
		imtauth::ContractActor actor;
		if (!CheckAccess(gqlRequest, tenantId, s_viewContractsPermission, actor, error)){
			response.errorMessage = error;

			return response;
		}

		productId = actor.productId;
	}
	else{
		if (!ReadUser(gqlRequest, userId, error)){
			response.errorMessage = error;

			return response;
		}

		productId = imtgql::GetRequestProductId(gqlRequest);
	}

	imtauth::UserContractProposal proposal;
	bool isFound = false;
	if (!m_proposalsCompPtr->GetProposal(input.proposalId.value_or(QByteArray()), proposal, isFound)){
		response.errorMessage = QStringLiteral("The proposal could not be read");

		return response;
	}

	const bool isOfSide = isFound
				&& (tenantId.isEmpty() || proposal.tenantId == tenantId)
				&& (userId.isEmpty() || proposal.userId == userId)
				&& (productId.isEmpty() || proposal.productId == productId);
	if (!isOfSide){
		response.errorMessage = s_notConcerned;

		return response;
	}

	response.proposal = CreateItem(proposal);

	return response;
}


sdlauth::CContractProposalPayload CContractProposalControllerComp::OnProposeContract(
			const sdlauth::CProposeContractGqlRequest& proposeContractRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::ProposeContractRequestArguments arguments = proposeContractRequest.GetRequestedArguments();
	const sdlauth::CProposeContractInput input = arguments.input ? *arguments.input : sdlauth::CProposeContractInput();
	const QByteArray tenantId = input.tenantId.value_or(QByteArray());
	const QString name = input.name.value_or(QString()).trimmed();
	const QString terms = input.terms.value_or(QString());
	const QString message = input.message.value_or(QString()).trimmed();

	sdlauth::CContractProposalPayload response;
	auto refuse = [&response](const QString& reason){
		response.errorMessage = reason;

		return response;
	};

	QByteArray userId;
	QString error;
	if (!ReadUser(gqlRequest, userId, error)){
		return refuse(error);
	}

	const QByteArray productId = imtgql::GetRequestProductId(gqlRequest);
	if (productId.isEmpty()){
		return refuse(QStringLiteral("The product of the contract is required"));
	}

	if (tenantId.isEmpty()){
		return refuse(QStringLiteral("Give the organization"));
	}

	if (name.isEmpty() || name.size() > s_maxNameLength){
		return refuse(QStringLiteral("Give the name of the contract, at most %1 characters").arg(s_maxNameLength));
	}

	if (terms.size() > s_maxTermsLength){
		return refuse(QStringLiteral("The terms are too long"));
	}

	if (message.size() > s_maxMessageLength){
		return refuse(QStringLiteral("The message is too long"));
	}

	// The same answer for an organization that does not exist and for one that does not know the user
	bool isKnown = false;
	if (!IsKnownTo(userId, tenantId, isKnown)){
		return refuse(QStringLiteral("The connections of the user could not be read"));
	}

	if (!isKnown){
		return refuse(QStringLiteral("The user is not connected to the organization"));
	}

	int pendingCount = 0;
	if (!m_proposalsCompPtr->CountPendingProposals(userId, pendingCount)){
		return refuse(QStringLiteral("The proposals could not be read"));
	}

	if (pendingCount >= s_maxPendingProposalsOfUser){
		return refuse(QStringLiteral("Too many proposals are pending"));
	}

	imtauth::UserContractProposal proposal;
	proposal.productId = productId;
	proposal.tenantId = tenantId;
	proposal.userId = userId;
	proposal.name = name;
	proposal.terms = terms;
	proposal.message = message;
	if (!m_proposalsCompPtr->AddProposal(proposal)){
		return refuse(QStringLiteral("The proposal could not be stored"));
	}

	response.proposalId = proposal.proposalId;
	NotifyProposed(proposal);

	return response;
}


sdlauth::CContractProposalCommandPayload CContractProposalControllerComp::OnWithdrawContractProposal(
			const sdlauth::CWithdrawContractProposalGqlRequest& withdrawContractProposalRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::WithdrawContractProposalRequestArguments arguments = withdrawContractProposalRequest.GetRequestedArguments();
	const QByteArray proposalId = arguments.input ? arguments.input->proposalId.value_or(QByteArray()) : QByteArray();

	QByteArray userId;
	QString error;
	if (!ReadUser(gqlRequest, userId, error)){
		return Refused(error);
	}

	imtauth::UserContractProposal proposal;
	bool isFound = false;
	if (!m_proposalsCompPtr->GetProposal(proposalId, proposal, isFound)){
		return Refused(QStringLiteral("The proposal could not be read"));
	}

	if (!isFound || proposal.userId != userId){
		return Refused(s_notConcerned);
	}

	if (proposal.status != imtauth::UserContractProposal::S_PENDING){
		return Refused(QStringLiteral("The proposal is not pending"));
	}

	bool isClosed = false;
	if (!m_proposalsCompPtr->CloseProposal(proposalId, imtauth::UserContractProposal::S_WITHDRAWN, QByteArray(), QString(), userId, isClosed)){
		return Refused(QStringLiteral("The proposal could not be changed"));
	}

	if (!isClosed){
		return Refused(QStringLiteral("The proposal is not pending"));
	}

	NotifyClosed(proposal, imtauth::UserContractProposal::S_WITHDRAWN);

	sdlauth::CContractProposalCommandPayload response;
	response.success = true;

	return response;
}


sdlauth::CContractProposalCommandPayload CContractProposalControllerComp::OnAcceptContractProposal(
			const sdlauth::CAcceptContractProposalGqlRequest& acceptContractProposalRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::AcceptContractProposalRequestArguments arguments = acceptContractProposalRequest.GetRequestedArguments();
	const sdlauth::CAcceptContractProposalInput input = arguments.input ? *arguments.input : sdlauth::CAcceptContractProposalInput();

	imtauth::ContractActor actor;
	imtauth::UserContractProposal proposal;
	QString error;
	if (!CheckAccess(gqlRequest, input.tenantId.value_or(QByteArray()), s_editContractsPermission, actor, error)
				|| !ReadPendingProposal(input.proposalId.value_or(QByteArray()), actor, proposal, error)){
		return Refused(error);
	}

	// A contract with people of the organization: the user in its list, who accepts the terms the organization signs
	imtauth::IContractInfoUniquePtr draftPtr = m_contractFactoryCompPtr.CreateInstance();
	if (!draftPtr.IsValid()){
		return Refused(QStringLiteral("The contract could not be created"));
	}

	imtauth::IContractInfo::Party audience;
	audience.kind = imtauth::IContractInfo::PK_AUDIENCE;
	draftPtr->SetName(proposal.name);
	draftPtr->SetTerms(proposal.terms);
	draftPtr->SetPersonalAcceptanceRequired(true);
	draftPtr->SetParties({audience});

	const QByteArray contractId = m_contractManagerCompPtr->CreateContract(actor, *draftPtr, error);
	if (contractId.isEmpty()){
		return Refused(error);
	}

	// The draft goes when the proposal cannot be accepted after all
	auto removeDraft = [this, &actor, &contractId](){
		QString removeError;
		if (!m_contractManagerCompPtr->RemoveContract(actor, contractId, removeError)){
			SendWarningMessage(0, QStringLiteral("The draft '%1' of a proposal could not be removed: %2").arg(QString::fromUtf8(contractId), removeError));
		}
	};

	imtauth::ContractAudienceAddRequest addRequest;
	addRequest.contractId = contractId;
	addRequest.source = imtauth::ContractAudienceEntry::S_USER_REQUEST;
	addRequest.acceptanceRequired = 1;
	addRequest.userIds = {proposal.userId};

	imtauth::ContractAudienceChange change;
	if (!m_contractManagerCompPtr->AddContractAudience(actor, addRequest, change, error)){
		removeDraft();

		return Refused(error);
	}

	// The list takes the users the organization knows only: the user may have left it meanwhile
	if (change.addedCount + change.alreadyCount == 0){
		removeDraft();

		return Refused(QStringLiteral("The user is not connected to the organization any more"));
	}

	bool isClosed = false;
	const bool isStored = m_proposalsCompPtr->CloseProposal(proposal.proposalId, imtauth::UserContractProposal::S_ACCEPTED, contractId, QString(), actor.userId, isClosed);
	if (!isStored || !isClosed){
		removeDraft();

		// Withdrawn or answered by another meanwhile
		return Refused(isStored ? QStringLiteral("The proposal is not pending") : QStringLiteral("The proposal could not be changed"));
	}

	NotifyClosed(proposal, imtauth::UserContractProposal::S_ACCEPTED);

	sdlauth::CContractProposalCommandPayload response;
	response.success = true;
	response.contractId = contractId;

	return response;
}


sdlauth::CContractProposalCommandPayload CContractProposalControllerComp::OnDeclineContractProposal(
			const sdlauth::CDeclineContractProposalGqlRequest& declineContractProposalRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::DeclineContractProposalRequestArguments arguments = declineContractProposalRequest.GetRequestedArguments();
	const sdlauth::CDeclineContractProposalInput input = arguments.input ? *arguments.input : sdlauth::CDeclineContractProposalInput();
	const QString reason = input.reason.value_or(QString()).trimmed();

	imtauth::ContractActor actor;
	imtauth::UserContractProposal proposal;
	QString error;
	if (!CheckAccess(gqlRequest, input.tenantId.value_or(QByteArray()), s_editContractsPermission, actor, error)){
		return Refused(error);
	}

	if (reason.size() > s_maxMessageLength){
		return Refused(QStringLiteral("The reason is too long"));
	}

	if (!ReadPendingProposal(input.proposalId.value_or(QByteArray()), actor, proposal, error)){
		return Refused(error);
	}

	bool isClosed = false;
	if (!m_proposalsCompPtr->CloseProposal(proposal.proposalId, imtauth::UserContractProposal::S_DECLINED, QByteArray(), reason, actor.userId, isClosed)){
		return Refused(QStringLiteral("The proposal could not be changed"));
	}

	if (!isClosed){
		return Refused(QStringLiteral("The proposal is not pending"));
	}

	NotifyClosed(proposal, imtauth::UserContractProposal::S_DECLINED);

	sdlauth::CContractProposalCommandPayload response;
	response.success = true;

	return response;
}


// private methods

bool CContractProposalControllerComp::ReadUser(const ::imtgql::CGqlRequest& gqlRequest, QByteArray& userId, QString& errorMessage) const
{
	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	userId = contextPtr != nullptr ? contextPtr->GetUserId() : QByteArray();
	if (userId.isEmpty() || contextPtr->GetUserInfo() == nullptr){
		userId.clear();
		errorMessage = QStringLiteral("Nobody is signed in");

		return false;
	}

	return true;
}


bool CContractProposalControllerComp::CheckAccess(
			const ::imtgql::CGqlRequest& gqlRequest,
			const QByteArray& tenantId,
			const QByteArray& permission,
			imtauth::ContractActor& actor,
			QString& errorMessage) const
{
	actor = imtauth::ContractActor();
	if (tenantId.isEmpty()){
		errorMessage = QStringLiteral("Give the organization");

		return false;
	}

	if (!HasTenantManageAccess(*m_tenantManagerCompPtr, m_membershipManagerCompPtr.GetPtr(), gqlRequest, tenantId, {permission}, errorMessage)){
		return false;
	}

	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	const imtauth::IUserInfo* userInfoPtr = (contextPtr != nullptr) ? contextPtr->GetUserInfo() : nullptr;
	actor.tenantId = tenantId;
	actor.userId = (contextPtr != nullptr) ? contextPtr->GetUserId() : QByteArray();
	actor.userName = (userInfoPtr != nullptr) ? userInfoPtr->GetName() : QString();
	actor.productId = imtgql::GetRequestProductId(gqlRequest);

	return true;
}


bool CContractProposalControllerComp::ReadPendingProposal(
			const QByteArray& proposalId,
			const imtauth::ContractActor& actor,
			imtauth::UserContractProposal& proposal,
			QString& errorMessage) const
{
	bool isFound = false;
	if (!m_proposalsCompPtr->GetProposal(proposalId, proposal, isFound)){
		errorMessage = QStringLiteral("The proposal could not be read");

		return false;
	}

	if (!isFound || proposal.tenantId != actor.tenantId || proposal.productId != actor.productId){
		errorMessage = s_notConcerned;

		return false;
	}

	if (proposal.status != imtauth::UserContractProposal::S_PENDING){
		errorMessage = QStringLiteral("The proposal is not pending");

		return false;
	}

	return true;
}


bool CContractProposalControllerComp::IsKnownTo(const QByteArray& userId, const QByteArray& tenantId, bool& isKnown) const
{
	isKnown = false;

	imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(tenantId);
	if (!tenantPtr.IsValid()){
		// An organization that does not exist knows nobody
		return true;
	}

	if (tenantPtr->GetOwnerId() == userId || m_membershipManagerCompPtr->IsMember(userId, tenantId)){
		isKnown = true;

		return true;
	}

	imtauth::UserConnection::Channel channel = imtauth::UserConnection::C_CODE;

	return m_connectionsCompPtr->FindConnection(tenantId, userId, isKnown, channel);
}


void CContractProposalControllerComp::NotifyProposed(const imtauth::UserContractProposal& proposal) const
{
	namespace tn = TenantNotification;

	if (!m_notificationSenderCompPtr.IsValid()){
		return;
	}

	imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(proposal.tenantId);
	if (!tenantPtr.IsValid()){
		SendWarningMessage(0, QStringLiteral("The organization '%1' could not be read: it is not told about a proposal").arg(QString::fromUtf8(proposal.tenantId)));

		return;
	}

	// Opened on the page of the proposals of the organization
	imtnotify::ObjectLinkInfo subject;
	subject.id = proposal.proposalId;
	subject.typeId = tn::s_contractProposalTypeId;
	subject.name = proposal.name;

	imtnotify::NotificationArguments arguments;
	arguments.append(imtnotify::NotificationArgument::Object(QByteArrayLiteral("organization"), tn::TenantLink(proposal.tenantId, tenantPtr->GetTenantName())));

	// The proposer is the actor: an owner who proposes to its own organization is not told about it
	const QByteArray groupKey = ProposalNotificationKey(proposal.proposalId);
	if (!tn::Send(m_notificationSenderCompPtr.GetPtr(), tenantPtr->GetOwnerId(), proposal.tenantId, tn::s_contractProposalReceived, subject,
				groupKey, istd::IInformationProvider::IC_INFO, tn::RequestUserLink(m_userCollectionCompPtr.GetPtr()), arguments, proposal.productId, groupKey)){
		SendWarningMessage(0, QStringLiteral("The organization '%1' could not be told about a proposal").arg(QString::fromUtf8(proposal.tenantId)));
	}
}


void CContractProposalControllerComp::NotifyClosed(const imtauth::UserContractProposal& proposal, imtauth::UserContractProposal::Status status) const
{
	namespace tn = TenantNotification;

	if (!m_notificationSenderCompPtr.IsValid()){
		return;
	}

	if (!tn::Withdraw(m_notificationSenderCompPtr.GetPtr(), proposal.tenantId, ProposalNotificationKey(proposal.proposalId), proposal.productId)){
		SendWarningMessage(0, QStringLiteral("The notification of the proposal '%1' could not be withdrawn").arg(QString::fromUtf8(proposal.proposalId)));
	}

	if (status != imtauth::UserContractProposal::S_ACCEPTED && status != imtauth::UserContractProposal::S_DECLINED){
		return;
	}

	imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(proposal.tenantId);
	const QString tenantName = tenantPtr.IsValid() ? tenantPtr->GetTenantName() : QString();

	// Opened among the proposals of the user, from every space
	imtnotify::ObjectLinkInfo subject;
	subject.id = proposal.proposalId;
	subject.typeId = tn::s_myContractProposalTypeId;
	subject.name = proposal.name;

	imtnotify::NotificationArguments arguments;
	arguments.append(imtnotify::NotificationArgument::Object(QByteArrayLiteral("partner"), tn::TenantLink(proposal.tenantId, tenantName)));

	const QByteArray typeId = status == imtauth::UserContractProposal::S_ACCEPTED ? tn::s_contractProposalAccepted : tn::s_contractProposalDeclined;
	const istd::IInformationProvider::InformationCategory severity = status == imtauth::UserContractProposal::S_ACCEPTED
				? istd::IInformationProvider::IC_INFO
				: istd::IInformationProvider::IC_WARNING;
	if (!tn::Send(m_notificationSenderCompPtr.GetPtr(), proposal.userId, QByteArray(), typeId, subject,
				QByteArray(), severity, tn::RequestUserLink(m_userCollectionCompPtr.GetPtr()), arguments, proposal.productId)){
		SendWarningMessage(0, QStringLiteral("The user could not be told about the answer to the proposal '%1'").arg(QString::fromUtf8(proposal.proposalId)));
	}
}


} // namespace imtauthgql


