// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CRemoteUserConnectionControllerComp.h>


// ImtCore includes
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/UserConnections.h>


namespace imtauthgql
{


// protected methods

// reimplemented (sdl::V1_0::imtauth::CUserConnectionsGqlHandlerCompBase)

sdl::V1_0::imtauth::CGetUserConnectionsPayload CRemoteUserConnectionControllerComp::OnGetMyConnections(
			const sdl::V1_0::imtauth::CGetMyConnectionsGqlRequest& /*getMyConnectionsRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CGetUserConnectionsPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CGetUserConnectionRequestsPayload CRemoteUserConnectionControllerComp::OnGetMyConnectionRequests(
			const sdl::V1_0::imtauth::CGetMyConnectionRequestsGqlRequest& /*getMyConnectionRequestsRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CGetUserConnectionRequestsPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CGetUserConnectionsPayload CRemoteUserConnectionControllerComp::OnGetUserConnections(
			const sdl::V1_0::imtauth::CGetUserConnectionsGqlRequest& /*getUserConnectionsRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CGetUserConnectionsPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CGetUserConnectionRequestsPayload CRemoteUserConnectionControllerComp::OnGetUserConnectionRequests(
			const sdl::V1_0::imtauth::CGetUserConnectionRequestsGqlRequest& /*getUserConnectionRequestsRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CGetUserConnectionRequestsPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CUserConnectionRequestPayload CRemoteUserConnectionControllerComp::OnRequestConnection(
			const sdl::V1_0::imtauth::CRequestConnectionGqlRequest& /*requestConnectionRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CUserConnectionRequestPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CUserConnectionCommandPayload CRemoteUserConnectionControllerComp::OnCancelMyConnectionRequest(
			const sdl::V1_0::imtauth::CCancelMyConnectionRequestGqlRequest& /*cancelMyConnectionRequestRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CUserConnectionCommandPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CUserConnectionCommandPayload CRemoteUserConnectionControllerComp::OnAnswerConnectionInvitation(
			const sdl::V1_0::imtauth::CAnswerConnectionInvitationGqlRequest& /*answerConnectionInvitationRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CUserConnectionCommandPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CUserConnectionCommandPayload CRemoteUserConnectionControllerComp::OnRemoveMyConnection(
			const sdl::V1_0::imtauth::CRemoveMyConnectionGqlRequest& /*removeMyConnectionRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CUserConnectionCommandPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CUserConnectionRequestPayload CRemoteUserConnectionControllerComp::OnInviteUserConnection(
			const sdl::V1_0::imtauth::CInviteUserConnectionGqlRequest& /*inviteUserConnectionRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CUserConnectionRequestPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CUserConnectionCommandPayload CRemoteUserConnectionControllerComp::OnAnswerUserConnectionRequest(
			const sdl::V1_0::imtauth::CAnswerUserConnectionRequestGqlRequest& /*answerUserConnectionRequestRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CUserConnectionCommandPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CUserConnectionCommandPayload CRemoteUserConnectionControllerComp::OnCancelUserConnectionInvitation(
			const sdl::V1_0::imtauth::CCancelUserConnectionInvitationGqlRequest& /*cancelUserConnectionInvitationRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CUserConnectionCommandPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CUserConnectionCommandPayload CRemoteUserConnectionControllerComp::OnRemoveUserConnection(
			const sdl::V1_0::imtauth::CRemoveUserConnectionGqlRequest& /*removeUserConnectionRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CUserConnectionCommandPayload>(gqlRequest, errorMessage);
}


} // namespace imtauthgql


