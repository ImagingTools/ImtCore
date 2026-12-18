// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CUserConnectionControllerComp.h>


// ImtCore includes
#include <imtauthgql/TenantAccess.h>
#include <imtauthgql/TenantNotifications.h>
#include <imtgql/CGqlRequestContextManager.h>
#include <imtsdl/imtsdl.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/UserConnections.h>


namespace imtauthgql
{


namespace sdlauth = sdl::V1_0::imtauth;


namespace
{


/// A portion of a list, never all of it
constexpr int s_defaultPageSize = 50;
constexpr int s_maxPageSize = 100;

/// The requests a user may have pending, and the invitations an organization: they are not a way to spam
constexpr int s_maxPendingRequestsOfUser = 20;
constexpr int s_maxPendingInvitationsOfOrganization = 500;
constexpr int s_maxMessageLength = 1000;
constexpr int s_maxIdentifierLength = 320;


// The notification of a pending request: withdrawn once it is answered
QByteArray RequestNotificationKey(const QByteArray& requestId)
{
	return QByteArrayLiteral("user-connection-request:") + requestId;
}


// The product of the request: its inbox shows the notification
QByteArray RequestProductId()
{
	const imtgql::IGqlContext* contextPtr = imtgql::CGqlRequestContextManager::GetContext();

	return contextPtr != nullptr ? contextPtr->GetProductId() : QByteArray();
}


int PageSize(int count)
{
	return qBound(0, count, s_maxPageSize);
}


sdlauth::UserConnectionChannel ToChannel(imtauth::UserConnection::Channel channel)
{
	switch (channel){
	case imtauth::UserConnection::C_DIRECTORY:
		return sdlauth::UserConnectionChannel::Directory;
	case imtauth::UserConnection::C_INVITATION:
		return sdlauth::UserConnectionChannel::Invitation;
	case imtauth::UserConnection::C_CONTRACT:
		return sdlauth::UserConnectionChannel::Contract;
	case imtauth::UserConnection::C_CREATION:
		return sdlauth::UserConnectionChannel::Creation;
	default:
		return sdlauth::UserConnectionChannel::Code;
	}
}


sdlauth::UserConnectionRequestStatus ToStatus(imtauth::UserConnectionRequest::Status status)
{
	switch (status){
	case imtauth::UserConnectionRequest::S_APPROVED:
		return sdlauth::UserConnectionRequestStatus::Approved;
	case imtauth::UserConnectionRequest::S_REJECTED:
		return sdlauth::UserConnectionRequestStatus::Rejected;
	case imtauth::UserConnectionRequest::S_CANCELED:
		return sdlauth::UserConnectionRequestStatus::Canceled;
	default:
		return sdlauth::UserConnectionRequestStatus::Pending;
	}
}


sdlauth::CGetUserConnectionsPayload CreateConnectionsPayload(const imtauth::UserConnectionPage& page)
{
	sdlauth::CGetUserConnectionsPayload retVal;
	retVal.connections.Emplace();
	for (const imtauth::UserConnection& connection : page.connections){
		sdlauth::CUserTenantConnection item;
		item.tenantId = connection.tenantId;
		item.tenantName = connection.tenantName;
		item.userId = connection.userId;
		item.userName = connection.userName;
		item.channel = ToChannel(connection.channel);
		item.connectedAt = imtsdl::ToSdlTime(connection.connectedAt);
		item.isRemovable = connection.channel != imtauth::UserConnection::C_CREATION;
		retVal.connections->push_back(item);
	}

	retVal.totalCount = page.totalCount;

	return retVal;
}


sdlauth::CGetUserConnectionRequestsPayload CreateRequestsPayload(const imtauth::UserConnectionRequestPage& page)
{
	sdlauth::CGetUserConnectionRequestsPayload retVal;
	retVal.requests.Emplace();
	for (const imtauth::UserConnectionRequest& request : page.requests){
		// An invitation that is not accepted tells nothing of the user who has the identifier
		const bool isUserShown = request.direction == imtauth::UserConnectionRequest::D_USER_ASKS
					|| request.status == imtauth::UserConnectionRequest::S_APPROVED;

		sdlauth::CUserConnectionRequest item;
		item.id = request.requestId;
		item.tenantId = request.tenantId;
		item.tenantName = request.tenantName;
		if (isUserShown){
			item.userId = request.userId;
		}

		item.userName = request.userName;
		item.direction = request.direction == imtauth::UserConnectionRequest::D_ORGANIZATION_INVITES
					? sdlauth::UserConnectionDirection::OrganizationInvites
					: sdlauth::UserConnectionDirection::UserAsks;
		item.channel = ToChannel(request.channel);
		item.message = request.message;
		item.status = ToStatus(request.status);
		item.createdAt = imtsdl::ToSdlTime(request.createdAt);
		item.respondedAt = imtsdl::ToSdlTime(request.respondedAt);
		retVal.requests->push_back(item);
	}

	retVal.totalCount = page.totalCount;

	return retVal;
}


sdlauth::CUserConnectionCommandPayload Refused(const QString& reason)
{
	sdlauth::CUserConnectionCommandPayload retVal;
	retVal.success = false;
	retVal.errorMessage = reason;

	return retVal;
}


sdlauth::CUserConnectionCommandPayload Done()
{
	sdlauth::CUserConnectionCommandPayload retVal;
	retVal.success = true;

	return retVal;
}


} // anonymous namespace


// reimplemented (sdl::V1_0::imtauth::CUserConnectionsGqlHandlerCompBase)

sdlauth::CGetUserConnectionsPayload CUserConnectionControllerComp::OnGetMyConnections(
			const sdlauth::CGetMyConnectionsGqlRequest& getMyConnectionsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::GetMyConnectionsRequestArguments arguments = getMyConnectionsRequest.GetRequestedArguments();
	const sdlauth::CGetMyConnectionsInput input = arguments.input ? *arguments.input : sdlauth::CGetMyConnectionsInput();

	sdlauth::CGetUserConnectionsPayload response;
	QByteArray userId;
	QString error;
	if (!ReadUser(gqlRequest, userId, error)){
		response.errorMessage = error;

		return response;
	}

	imtauth::UserConnectionListRequest request;
	request.userId = userId;
	request.text = input.text.value_or(QString());
	request.offset = qMax(0, input.offset.value_or(0));
	request.count = PageSize(input.count.value_or(s_defaultPageSize));

	imtauth::UserConnectionPage page;
	if (!m_connectionsCompPtr->ListConnections(request, page)){
		response.errorMessage = QStringLiteral("The connections could not be read");

		return response;
	}

	return CreateConnectionsPayload(page);
}


sdlauth::CGetUserConnectionRequestsPayload CUserConnectionControllerComp::OnGetMyConnectionRequests(
			const sdlauth::CGetMyConnectionRequestsGqlRequest& getMyConnectionRequestsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::GetMyConnectionRequestsRequestArguments arguments = getMyConnectionRequestsRequest.GetRequestedArguments();
	const sdlauth::CGetMyConnectionRequestsInput input = arguments.input ? *arguments.input : sdlauth::CGetMyConnectionRequestsInput();

	sdlauth::CGetUserConnectionRequestsPayload response;
	QByteArray userId;
	QString error;
	if (!ReadUser(gqlRequest, userId, error)){
		response.errorMessage = error;

		return response;
	}

	imtauth::UserConnectionRequestListRequest request;
	request.userId = userId;
	if (input.toAnswerOnly.value_or(false)){
		request.direction = imtauth::UserConnectionRequest::D_ORGANIZATION_INVITES;
	}
	request.offset = qMax(0, input.offset.value_or(0));
	request.count = PageSize(input.count.value_or(s_defaultPageSize));

	imtauth::UserConnectionRequestPage page;
	if (!m_connectionsCompPtr->ListRequests(request, page)){
		response.errorMessage = QStringLiteral("The connection requests could not be read");

		return response;
	}

	return CreateRequestsPayload(page);
}


sdlauth::CGetUserConnectionsPayload CUserConnectionControllerComp::OnGetUserConnections(
			const sdlauth::CGetUserConnectionsGqlRequest& getUserConnectionsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::GetUserConnectionsRequestArguments arguments = getUserConnectionsRequest.GetRequestedArguments();
	const sdlauth::CGetUserConnectionsInput input = arguments.input ? *arguments.input : sdlauth::CGetUserConnectionsInput();
	const QByteArray tenantId = input.tenantId.value_or(QByteArray());

	sdlauth::CGetUserConnectionsPayload response;
	QString error;
	if (!HasOrganizationAccess(gqlRequest, tenantId, {s_viewOrganizationConnectionsPermission}, error)){
		response.errorMessage = error;

		return response;
	}

	imtauth::UserConnectionListRequest request;
	request.tenantId = tenantId;
	request.text = input.text.value_or(QString());
	request.offset = qMax(0, input.offset.value_or(0));
	request.count = PageSize(input.count.value_or(s_defaultPageSize));

	imtauth::UserConnectionPage page;
	if (!m_connectionsCompPtr->ListConnections(request, page)){
		response.errorMessage = QStringLiteral("The connections could not be read");

		return response;
	}

	return CreateConnectionsPayload(page);
}


sdlauth::CGetUserConnectionRequestsPayload CUserConnectionControllerComp::OnGetUserConnectionRequests(
			const sdlauth::CGetUserConnectionRequestsGqlRequest& getUserConnectionRequestsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::GetUserConnectionRequestsRequestArguments arguments = getUserConnectionRequestsRequest.GetRequestedArguments();
	const sdlauth::CGetUserConnectionRequestsInput input = arguments.input ? *arguments.input : sdlauth::CGetUserConnectionRequestsInput();
	const QByteArray tenantId = input.tenantId.value_or(QByteArray());

	sdlauth::CGetUserConnectionRequestsPayload response;
	QString error;
	if (!HasOrganizationAccess(gqlRequest, tenantId, {s_viewOrganizationConnectionsPermission}, error)){
		response.errorMessage = error;

		return response;
	}

	imtauth::UserConnectionRequestListRequest request;
	request.tenantId = tenantId;
	if (input.toAnswerOnly.value_or(false)){
		request.direction = imtauth::UserConnectionRequest::D_USER_ASKS;
	}
	request.text = input.text.value_or(QString());
	request.offset = qMax(0, input.offset.value_or(0));
	request.count = PageSize(input.count.value_or(s_defaultPageSize));

	imtauth::UserConnectionRequestPage page;
	if (!m_connectionsCompPtr->ListRequests(request, page)){
		response.errorMessage = QStringLiteral("The connection requests could not be read");

		return response;
	}

	return CreateRequestsPayload(page);
}


sdlauth::CUserConnectionRequestPayload CUserConnectionControllerComp::OnRequestConnection(
			const sdlauth::CRequestConnectionGqlRequest& requestConnectionRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::RequestConnectionRequestArguments arguments = requestConnectionRequest.GetRequestedArguments();
	const sdlauth::CRequestConnectionInput input = arguments.input ? *arguments.input : sdlauth::CRequestConnectionInput();
	const QString connectionCode = input.connectionCode.value_or(QString()).trimmed();
	const QByteArray listedTenantId = input.tenantId.value_or(QByteArray());
	const QString message = input.message.value_or(QString()).trimmed();

	sdlauth::CUserConnectionRequestPayload response;
	auto refuse = [&response](const QString& reason){
		response.errorMessage = reason;

		return response;
	};

	QByteArray userId;
	QString error;
	if (!ReadUser(gqlRequest, userId, error)){
		return refuse(error);
	}

	if (connectionCode.isEmpty() == listedTenantId.isEmpty()){
		return refuse(QStringLiteral("Give the connection code of the organization or an organization of the directory"));
	}

	if (message.size() > s_maxMessageLength){
		return refuse(QStringLiteral("The message is too long"));
	}

	// The same answer for a code no organization has and for one that does not connect by code
	QByteArray tenantId = listedTenantId;
	imtauth::UserConnection::Channel channel = imtauth::UserConnection::C_DIRECTORY;
	if (!connectionCode.isEmpty()){
		channel = imtauth::UserConnection::C_CODE;
		tenantId = m_connectionRequestManagerCompPtr.IsValid() ? m_connectionRequestManagerCompPtr->FindTenantByConnectionCode(connectionCode) : QByteArray();
		if (tenantId.isEmpty() || !m_connectionRequestManagerCompPtr->GetAllowConnectionsByCode(tenantId)){
			return refuse(QStringLiteral("No organization connects by this code"));
		}
	}
	else{
		imtauth::ITenantDirectoryProfileUniquePtr profilePtr = m_directoryCompPtr.IsValid() ? m_directoryCompPtr->GetProfile(tenantId) : nullptr;
		if (!profilePtr.IsValid() || !profilePtr->IsListed()){
			return refuse(QStringLiteral("The organization is not listed in the directory"));
		}
	}

	bool worksIn = false;
	if (!WorksIn(userId, tenantId, worksIn)){
		return refuse(QStringLiteral("The organization could not be read"));
	}

	if (worksIn){
		return refuse(QStringLiteral("The user works in the organization"));
	}

	bool isConnected = false;
	imtauth::UserConnection::Channel connectedChannel = imtauth::UserConnection::C_CODE;
	if (!m_connectionsCompPtr->FindConnection(tenantId, userId, isConnected, connectedChannel)){
		return refuse(QStringLiteral("The connections could not be read"));
	}

	if (isConnected){
		return refuse(QStringLiteral("The user is connected to the organization already"));
	}

	int pendingCount = 0;
	if (!m_connectionsCompPtr->CountPendingRequests(QByteArray(), userId, imtauth::UserConnectionRequest::D_USER_ASKS, pendingCount)){
		return refuse(QStringLiteral("The connection requests could not be read"));
	}

	if (pendingCount >= s_maxPendingRequestsOfUser){
		return refuse(QStringLiteral("Too many connection requests are pending"));
	}

	imtauth::UserConnectionRequest request;
	request.tenantId = tenantId;
	request.userId = userId;
	request.direction = imtauth::UserConnectionRequest::D_USER_ASKS;
	request.channel = channel;
	request.message = message;
	request.createdByUserId = userId;

	bool isDuplicate = false;
	if (!m_connectionsCompPtr->AddRequest(request, isDuplicate)){
		return refuse(QStringLiteral("The connection request could not be stored"));
	}

	// An invitation of the organization the user has not answered is pending too
	if (isDuplicate){
		return refuse(QStringLiteral("A connection request between the user and the organization is pending already"));
	}

	response.requestId = request.requestId;
	NotifyOrganization(tenantId, TenantNotification::s_userConnectionRequested, request.requestId, RequestNotificationKey(request.requestId), istd::IInformationProvider::IC_INFO);

	return response;
}


sdlauth::CUserConnectionCommandPayload CUserConnectionControllerComp::OnCancelMyConnectionRequest(
			const sdlauth::CCancelMyConnectionRequestGqlRequest& cancelMyConnectionRequestRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::CancelMyConnectionRequestRequestArguments arguments = cancelMyConnectionRequestRequest.GetRequestedArguments();
	const QByteArray requestId = arguments.input ? arguments.input->requestId.value_or(QByteArray()) : QByteArray();

	QByteArray userId;
	QString error;
	if (!ReadUser(gqlRequest, userId, error)){
		return Refused(error);
	}

	return CloseRequest(requestId, QByteArray(), userId, imtauth::UserConnectionRequest::D_USER_ASKS, imtauth::UserConnectionRequest::S_CANCELED, userId);
}


sdlauth::CUserConnectionCommandPayload CUserConnectionControllerComp::OnAnswerConnectionInvitation(
			const sdlauth::CAnswerConnectionInvitationGqlRequest& answerConnectionInvitationRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::AnswerConnectionInvitationRequestArguments arguments = answerConnectionInvitationRequest.GetRequestedArguments();
	const sdlauth::CAnswerConnectionInvitationInput input = arguments.input ? *arguments.input : sdlauth::CAnswerConnectionInvitationInput();

	QByteArray userId;
	QString error;
	if (!ReadUser(gqlRequest, userId, error)){
		return Refused(error);
	}

	return CloseRequest(
				input.requestId.value_or(QByteArray()),
				QByteArray(),
				userId,
				imtauth::UserConnectionRequest::D_ORGANIZATION_INVITES,
				input.isAccepted.value_or(false) ? imtauth::UserConnectionRequest::S_APPROVED : imtauth::UserConnectionRequest::S_REJECTED,
				userId);
}


sdlauth::CUserConnectionCommandPayload CUserConnectionControllerComp::OnRemoveMyConnection(
			const sdlauth::CRemoveMyConnectionGqlRequest& removeMyConnectionRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::RemoveMyConnectionRequestArguments arguments = removeMyConnectionRequest.GetRequestedArguments();
	const QByteArray tenantId = arguments.input ? arguments.input->tenantId.value_or(QByteArray()) : QByteArray();

	QByteArray userId;
	QString error;
	if (!ReadUser(gqlRequest, userId, error)){
		return Refused(error);
	}

	return RemoveConnection(tenantId, userId, true);
}


sdlauth::CUserConnectionRequestPayload CUserConnectionControllerComp::OnInviteUserConnection(
			const sdlauth::CInviteUserConnectionGqlRequest& inviteUserConnectionRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::InviteUserConnectionRequestArguments arguments = inviteUserConnectionRequest.GetRequestedArguments();
	const sdlauth::CInviteUserConnectionInput input = arguments.input ? *arguments.input : sdlauth::CInviteUserConnectionInput();
	const QByteArray tenantId = input.tenantId.value_or(QByteArray());
	const QString identifier = input.identifier.value_or(QString()).trimmed();
	const QString message = input.message.value_or(QString()).trimmed();

	sdlauth::CUserConnectionRequestPayload response;
	auto refuse = [&response](const QString& reason){
		response.errorMessage = reason;

		return response;
	};

	QString error;
	if (!HasOrganizationAccess(gqlRequest, tenantId, {s_connectOrganizationPermission}, error)){
		return refuse(error);
	}

	if (identifier.isEmpty() || identifier.size() > s_maxIdentifierLength){
		return refuse(QStringLiteral("Give the login or the e-mail of the user"));
	}

	if (message.size() > s_maxMessageLength){
		return refuse(QStringLiteral("The message is too long"));
	}

	int pendingCount = 0;
	if (!m_connectionsCompPtr->CountPendingRequests(tenantId, QByteArray(), imtauth::UserConnectionRequest::D_ORGANIZATION_INVITES, pendingCount)){
		return refuse(QStringLiteral("The connection requests could not be read"));
	}

	if (pendingCount >= s_maxPendingInvitationsOfOrganization){
		return refuse(QStringLiteral("Too many invitations are pending"));
	}

	QByteArray userId;
	if (!m_connectionsCompPtr->FindUser(identifier, userId)){
		return refuse(QStringLiteral("The invitation could not be sent"));
	}

	// The organization knows its members and its connections: of them it may be told
	if (!userId.isEmpty()){
		bool worksIn = false;
		bool isConnected = false;
		imtauth::UserConnection::Channel channel = imtauth::UserConnection::C_CODE;
		if (!WorksIn(userId, tenantId, worksIn) || !m_connectionsCompPtr->FindConnection(tenantId, userId, isConnected, channel)){
			return refuse(QStringLiteral("The invitation could not be sent"));
		}

		if (worksIn || isConnected){
			return refuse(QStringLiteral("The user is a member of the organization or connected to it already"));
		}
	}

	QByteArray callerId;
	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	if (contextPtr != nullptr){
		callerId = contextPtr->GetUserId();
	}

	imtauth::UserConnectionRequest request;
	request.tenantId = tenantId;
	request.userId = userId;
	request.identifier = identifier;
	request.direction = imtauth::UserConnectionRequest::D_ORGANIZATION_INVITES;
	request.channel = imtauth::UserConnection::C_INVITATION;
	request.message = message;
	request.createdByUserId = callerId;

	// A pending one is not sent again, with the same answer: whether another identifier names the same user is not told
	bool isDuplicate = false;
	if (!m_connectionsCompPtr->AddRequest(request, isDuplicate)){
		return refuse(QStringLiteral("The invitation could not be sent"));
	}

	if (!isDuplicate){
		response.requestId = request.requestId;
		if (!userId.isEmpty()){
			NotifyUser(userId, tenantId, TenantNotification::s_userConnectionInvited, RequestNotificationKey(request.requestId), istd::IInformationProvider::IC_INFO);
		}
	}

	return response;
}


sdlauth::CUserConnectionCommandPayload CUserConnectionControllerComp::OnAnswerUserConnectionRequest(
			const sdlauth::CAnswerUserConnectionRequestGqlRequest& answerUserConnectionRequestRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::AnswerUserConnectionRequestRequestArguments arguments = answerUserConnectionRequestRequest.GetRequestedArguments();
	const sdlauth::CAnswerUserConnectionRequestInput input = arguments.input ? *arguments.input : sdlauth::CAnswerUserConnectionRequestInput();
	const QByteArray tenantId = input.tenantId.value_or(QByteArray());

	QString error;
	if (!HasOrganizationAccess(gqlRequest, tenantId, {s_connectOrganizationPermission}, error)){
		return Refused(error);
	}

	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();

	return CloseRequest(
				input.requestId.value_or(QByteArray()),
				tenantId,
				QByteArray(),
				imtauth::UserConnectionRequest::D_USER_ASKS,
				input.isApproved.value_or(false) ? imtauth::UserConnectionRequest::S_APPROVED : imtauth::UserConnectionRequest::S_REJECTED,
				contextPtr != nullptr ? contextPtr->GetUserId() : QByteArray());
}


sdlauth::CUserConnectionCommandPayload CUserConnectionControllerComp::OnCancelUserConnectionInvitation(
			const sdlauth::CCancelUserConnectionInvitationGqlRequest& cancelUserConnectionInvitationRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::CancelUserConnectionInvitationRequestArguments arguments = cancelUserConnectionInvitationRequest.GetRequestedArguments();
	const sdlauth::CTenantUserConnectionRequestInput input = arguments.input ? *arguments.input : sdlauth::CTenantUserConnectionRequestInput();
	const QByteArray tenantId = input.tenantId.value_or(QByteArray());

	QString error;
	if (!HasOrganizationAccess(gqlRequest, tenantId, {s_connectOrganizationPermission}, error)){
		return Refused(error);
	}

	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();

	return CloseRequest(
				input.requestId.value_or(QByteArray()),
				tenantId,
				QByteArray(),
				imtauth::UserConnectionRequest::D_ORGANIZATION_INVITES,
				imtauth::UserConnectionRequest::S_CANCELED,
				contextPtr != nullptr ? contextPtr->GetUserId() : QByteArray());
}


sdlauth::CUserConnectionCommandPayload CUserConnectionControllerComp::OnRemoveUserConnection(
			const sdlauth::CRemoveUserConnectionGqlRequest& removeUserConnectionRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	const sdlauth::RemoveUserConnectionRequestArguments arguments = removeUserConnectionRequest.GetRequestedArguments();
	const sdlauth::CRemoveUserConnectionInput input = arguments.input ? *arguments.input : sdlauth::CRemoveUserConnectionInput();
	const QByteArray tenantId = input.tenantId.value_or(QByteArray());

	QString error;
	if (!HasOrganizationAccess(gqlRequest, tenantId, {s_removeOrganizationConnectionPermission}, error)){
		return Refused(error);
	}

	return RemoveConnection(tenantId, input.userId.value_or(QByteArray()), false);
}


// private methods

bool CUserConnectionControllerComp::ReadUser(const ::imtgql::CGqlRequest& gqlRequest, QByteArray& userId, QString& errorMessage) const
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


bool CUserConnectionControllerComp::HasOrganizationAccess(
			const ::imtgql::CGqlRequest& gqlRequest,
			const QByteArray& tenantId,
			const QByteArrayList& permissions,
			QString& errorMessage) const
{
	if (tenantId.isEmpty()){
		errorMessage = QStringLiteral("Give the organization");

		return false;
	}

	return HasTenantManageAccess(*m_tenantManagerCompPtr, m_membershipManagerCompPtr.GetPtr(), gqlRequest, tenantId, permissions, errorMessage);
}


bool CUserConnectionControllerComp::WorksIn(const QByteArray& userId, const QByteArray& tenantId, bool& worksIn) const
{
	worksIn = false;

	imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(tenantId);
	if (!tenantPtr.IsValid()){
		return false;
	}

	worksIn = tenantPtr->GetOwnerId() == userId || m_membershipManagerCompPtr->IsMember(userId, tenantId);

	return true;
}


sdlauth::CUserConnectionCommandPayload CUserConnectionControllerComp::CloseRequest(
			const QByteArray& requestId,
			const QByteArray& tenantId,
			const QByteArray& userId,
			imtauth::UserConnectionRequest::Direction direction,
			imtauth::UserConnectionRequest::Status status,
			const QByteArray& respondedByUserId) const
{
	imtauth::UserConnectionRequest request;
	bool isFound = false;
	if (!m_connectionsCompPtr->GetRequest(requestId, request, isFound)){
		return Refused(QStringLiteral("The connection request could not be read"));
	}

	// One answer for a request of another side and for none: whether it exists is not told
	const bool isOfSide = isFound
				&& request.direction == direction
				&& (tenantId.isEmpty() || request.tenantId == tenantId)
				&& (userId.isEmpty() || request.userId == userId);
	if (!isOfSide){
		return Refused(QStringLiteral("The connection request does not concern you"));
	}

	if (request.status != imtauth::UserConnectionRequest::S_PENDING){
		return Refused(QStringLiteral("The connection request is not pending"));
	}

	bool isClosed = false;
	if (!m_connectionsCompPtr->CloseRequest(requestId, status, respondedByUserId, isClosed)){
		return Refused(QStringLiteral("The connection request could not be changed"));
	}

	if (!isClosed){
		return Refused(QStringLiteral("The connection request is not pending"));
	}

	// The other side learns the answer; a cancelled request only disappears
	WithdrawRequest(requestId, request.tenantId);
	const bool isApproved = status == imtauth::UserConnectionRequest::S_APPROVED;
	if (status == imtauth::UserConnectionRequest::S_APPROVED || status == imtauth::UserConnectionRequest::S_REJECTED){
		const istd::IInformationProvider::InformationCategory severity = isApproved ? istd::IInformationProvider::IC_INFO : istd::IInformationProvider::IC_WARNING;
		if (request.direction == imtauth::UserConnectionRequest::D_USER_ASKS){
			NotifyUser(request.userId, request.tenantId,
						isApproved ? TenantNotification::s_userConnectionRequestAccepted : TenantNotification::s_userConnectionRequestDeclined, QByteArray(), severity);
		}
		else{
			NotifyOrganization(request.tenantId,
						isApproved ? TenantNotification::s_userConnectionInvitationAccepted : TenantNotification::s_userConnectionInvitationDeclined, requestId, QByteArray(), severity);
		}
	}

	return Done();
}


sdlauth::CUserConnectionCommandPayload CUserConnectionControllerComp::RemoveConnection(const QByteArray& tenantId, const QByteArray& userId, bool isByUser) const
{
	bool isConnected = false;
	imtauth::UserConnection::Channel channel = imtauth::UserConnection::C_CODE;
	if (!m_connectionsCompPtr->FindConnection(tenantId, userId, isConnected, channel)){
		return Refused(QStringLiteral("The connections could not be read"));
	}

	if (!isConnected){
		return Refused(QStringLiteral("The user is not connected to the organization"));
	}

	if (channel == imtauth::UserConnection::C_CREATION){
		return Refused(QStringLiteral("The organization created the user: the connection stays"));
	}

	bool isRemoved = false;
	if (!m_connectionsCompPtr->Disconnect(tenantId, userId, isRemoved)){
		return Refused(QStringLiteral("The connection could not be removed"));
	}

	if (isRemoved){
		if (isByUser){
			NotifyOrganization(tenantId, TenantNotification::s_userConnectionRemovedByUser, QByteArray(), QByteArray(), istd::IInformationProvider::IC_WARNING);
		}
		else{
			NotifyUser(userId, tenantId, TenantNotification::s_userConnectionRemovedByOrganization, QByteArray(), istd::IInformationProvider::IC_WARNING);
		}
	}

	return Done();
}


void CUserConnectionControllerComp::NotifyOrganization(
			const QByteArray& tenantId,
			const QByteArray& typeId,
			const QByteArray& requestId,
			const QByteArray& groupKey,
			istd::IInformationProvider::InformationCategory severity) const
{
	namespace tn = TenantNotification;

	if (!m_notificationSenderCompPtr.IsValid()){
		return;
	}

	imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(tenantId);
	if (!tenantPtr.IsValid()){
		SendWarningMessage(0, QStringLiteral("The organization '%1' could not be read: it is not told about a connected user").arg(QString::fromUtf8(tenantId)));

		return;
	}

	// Opened among the connected users of the organization
	imtnotify::ObjectLinkInfo subject;
	subject.id = requestId.isEmpty() ? tenantId : requestId;
	subject.typeId = tn::s_userConnectionRequestTypeId;
	subject.name = tenantPtr->GetTenantName();

	imtnotify::NotificationArguments arguments;
	arguments.append(imtnotify::NotificationArgument::Object(QByteArrayLiteral("organization"), tn::TenantLink(tenantId, tenantPtr->GetTenantName())));

	if (!tn::Send(m_notificationSenderCompPtr.GetPtr(), tenantPtr->GetOwnerId(), tenantId, typeId, subject, groupKey, severity,
				tn::RequestUserLink(m_userCollectionCompPtr.GetPtr()), arguments, RequestProductId())){
		SendWarningMessage(0, QStringLiteral("The organization '%1' could not be told about a connected user").arg(QString::fromUtf8(tenantId)));
	}
}


void CUserConnectionControllerComp::NotifyUser(
			const QByteArray& userId,
			const QByteArray& tenantId,
			const QByteArray& typeId,
			const QByteArray& groupKey,
			istd::IInformationProvider::InformationCategory severity) const
{
	namespace tn = TenantNotification;

	if (!m_notificationSenderCompPtr.IsValid()){
		return;
	}

	imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(tenantId);

	// A personal notification names no organization to switch to: it opens the organizations of the user
	imtnotify::ObjectLinkInfo subject;
	subject.id = tenantId;
	subject.typeId = tn::s_myConnectionTypeId;
	subject.name = tenantPtr.IsValid() ? tenantPtr->GetTenantName() : QString();

	if (!tn::Send(m_notificationSenderCompPtr.GetPtr(), userId, QByteArray(), typeId, subject, groupKey, severity,
				tn::RequestUserLink(m_userCollectionCompPtr.GetPtr()), imtnotify::NotificationArguments(), RequestProductId())){
		SendWarningMessage(0, QStringLiteral("The user could not be told about the organization '%1'").arg(QString::fromUtf8(tenantId)));
	}
}


void CUserConnectionControllerComp::WithdrawRequest(const QByteArray& requestId, const QByteArray& tenantId) const
{
	if (!m_notificationSenderCompPtr.IsValid()){
		return;
	}

	const QByteArray productId = RequestProductId();
	const QByteArray groupKey = RequestNotificationKey(requestId);
	if (!TenantNotification::Withdraw(m_notificationSenderCompPtr.GetPtr(), tenantId, groupKey, productId)
				|| !TenantNotification::Withdraw(m_notificationSenderCompPtr.GetPtr(), QByteArray(), groupKey, productId)){
		SendWarningMessage(0, QStringLiteral("The notification of the connection request '%1' could not be withdrawn").arg(QString::fromUtf8(requestId)));
	}
}


} // namespace imtauthgql


