// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtclientgql/TClientRequestManagerCompWrap.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/UserConnections_fwd.h>


namespace imtauthgql
{


/**
	The connections of the users to the organizations on the server of a product, kept by the authorization server.
*/
class CRemoteUserConnectionControllerComp: public imtclientgql::TClientRequestManagerCompWrap<sdl::V1_0::imtauth::CUserConnectionsGqlHandlerCompBase>
{
public:
	typedef imtclientgql::TClientRequestManagerCompWrap<sdl::V1_0::imtauth::CUserConnectionsGqlHandlerCompBase> BaseClass;

	I_BEGIN_COMPONENT(CRemoteUserConnectionControllerComp);
	I_END_COMPONENT;

protected:
	// reimplemented (sdl::V1_0::imtauth::CUserConnectionsGqlHandlerCompBase)
	virtual sdl::V1_0::imtauth::CGetUserConnectionsPayload OnGetMyConnections(
				const sdl::V1_0::imtauth::CGetMyConnectionsGqlRequest& getMyConnectionsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetUserConnectionRequestsPayload OnGetMyConnectionRequests(
				const sdl::V1_0::imtauth::CGetMyConnectionRequestsGqlRequest& getMyConnectionRequestsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetUserConnectionsPayload OnGetUserConnections(
				const sdl::V1_0::imtauth::CGetUserConnectionsGqlRequest& getUserConnectionsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetUserConnectionRequestsPayload OnGetUserConnectionRequests(
				const sdl::V1_0::imtauth::CGetUserConnectionRequestsGqlRequest& getUserConnectionRequestsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CUserConnectionRequestPayload OnRequestConnection(
				const sdl::V1_0::imtauth::CRequestConnectionGqlRequest& requestConnectionRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CUserConnectionCommandPayload OnCancelMyConnectionRequest(
				const sdl::V1_0::imtauth::CCancelMyConnectionRequestGqlRequest& cancelMyConnectionRequestRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CUserConnectionCommandPayload OnAnswerConnectionInvitation(
				const sdl::V1_0::imtauth::CAnswerConnectionInvitationGqlRequest& answerConnectionInvitationRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CUserConnectionCommandPayload OnRemoveMyConnection(
				const sdl::V1_0::imtauth::CRemoveMyConnectionGqlRequest& removeMyConnectionRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CUserConnectionRequestPayload OnInviteUserConnection(
				const sdl::V1_0::imtauth::CInviteUserConnectionGqlRequest& inviteUserConnectionRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CUserConnectionCommandPayload OnAnswerUserConnectionRequest(
				const sdl::V1_0::imtauth::CAnswerUserConnectionRequestGqlRequest& answerUserConnectionRequestRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CUserConnectionCommandPayload OnCancelUserConnectionInvitation(
				const sdl::V1_0::imtauth::CCancelUserConnectionInvitationGqlRequest& cancelUserConnectionInvitationRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CUserConnectionCommandPayload OnRemoveUserConnection(
				const sdl::V1_0::imtauth::CRemoveUserConnectionGqlRequest& removeUserConnectionRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
};


} // namespace imtauthgql


