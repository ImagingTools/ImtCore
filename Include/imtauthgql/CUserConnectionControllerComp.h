// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtbase/IObjectCollection.h>
#include <imtnotify/INotificationSender.h>
#include <imtauth/ITenantConnectionRequestManager.h>
#include <imtauth/ITenantDirectory.h>
#include <imtauth/ITenantManager.h>
#include <imtauth/ITenantMembershipManager.h>
#include <imtauth/IUserTenantConnections.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/UserConnections_fwd.h>


namespace imtauthgql
{


/**
	The connections of the users to the organizations.
	A signed in user, from wherever it works, asks an organization by its connection code or from the directory, answers
	the invitations it gets and removes its connections. An organization reads the users connected to it, answers their
	requests, invites a user by its login or e-mail and removes a connection: whether a user has the identifier is not told.
	The users an organization created stay connected to it.
*/
class CUserConnectionControllerComp: public sdl::V1_0::imtauth::CUserConnectionsGqlHandlerCompBase
{
public:
	typedef sdl::V1_0::imtauth::CUserConnectionsGqlHandlerCompBase BaseClass;

	I_BEGIN_COMPONENT(CUserConnectionControllerComp);
		I_ASSIGN(m_connectionsCompPtr, "UserConnections", "Connections of the users to the organizations", true, "UserConnections");
		I_ASSIGN(m_tenantManagerCompPtr, "TenantManager", "Organizations", true, "TenantManager");
		I_ASSIGN(m_membershipManagerCompPtr, "MembershipManager", "Members and their permissions in the organizations", true, "TenantMembershipManager");
		I_ASSIGN(m_connectionRequestManagerCompPtr, "ConnectionRequestManager", "Connection codes of the organizations; without it a user cannot ask by a code", false, "ConnectionRequestManager");
		I_ASSIGN(m_directoryCompPtr, "TenantDirectory", "Directory of the organizations; without it a user cannot ask an organization listed there", false, "TenantDirectory");
		I_ASSIGN(m_notificationSenderCompPtr, "NotificationSender", "Notification center that tells the other side about the requests, their answers and the removed connections", false, "NotificationSender");
		I_ASSIGN(m_userCollectionCompPtr, "UserCollection", "Users: the name of the user who acts", false, "UserCollection");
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

private:
	/**
		The signed in user.
		\return False, with the reason, when nobody is signed in.
	*/
	bool ReadUser(const ::imtgql::CGqlRequest& gqlRequest, QByteArray& userId, QString& errorMessage) const;

	/**
		The caller manages the connections of the organization with one of the permissions.
	*/
	bool HasOrganizationAccess(
				const ::imtgql::CGqlRequest& gqlRequest,
				const QByteArray& tenantId,
				const QByteArrayList& permissions,
				QString& errorMessage) const;

	/**
		The user works in the organization: a member or its owner.
		\return False if the membership could not be read.
	*/
	bool WorksIn(const QByteArray& userId, const QByteArray& tenantId, bool& worksIn) const;

	/**
		Close a pending request of the one side.
		\param tenantId	The organization the request must be of, or empty.
		\param userId	The user the request must be of, or empty.
	*/
	sdl::V1_0::imtauth::CUserConnectionCommandPayload CloseRequest(
				const QByteArray& requestId,
				const QByteArray& tenantId,
				const QByteArray& userId,
				imtauth::UserConnectionRequest::Direction direction,
				imtauth::UserConnectionRequest::Status status,
				const QByteArray& respondedByUserId) const;

	/**
		\param isByUser	The user removes it, else the organization.
	*/
	sdl::V1_0::imtauth::CUserConnectionCommandPayload RemoveConnection(const QByteArray& tenantId, const QByteArray& userId, bool isByUser) const;

	/**
		Tell the owner of the organization, in its inbox, about a request or a connection of a user.
	*/
	void NotifyOrganization(
				const QByteArray& tenantId,
				const QByteArray& typeId,
				const QByteArray& requestId,
				const QByteArray& groupKey,
				istd::IInformationProvider::InformationCategory severity) const;
	/**
		Tell the user, in its personal inbox, about an organization: it opens the organizations of the user.
	*/
	void NotifyUser(
				const QByteArray& userId,
				const QByteArray& tenantId,
				const QByteArray& typeId,
				const QByteArray& groupKey,
				istd::IInformationProvider::InformationCategory severity) const;
	/**
		Withdraw the notification of a request that is no longer pending, from both sides.
	*/
	void WithdrawRequest(const QByteArray& requestId, const QByteArray& tenantId) const;

private:
	I_REF(imtauth::IUserTenantConnections, m_connectionsCompPtr);
	I_REF(imtauth::ITenantManager, m_tenantManagerCompPtr);
	I_REF(imtauth::ITenantMembershipManager, m_membershipManagerCompPtr);
	I_REF(imtauth::ITenantConnectionRequestManager, m_connectionRequestManagerCompPtr);
	I_REF(imtauth::ITenantDirectory, m_directoryCompPtr);
	I_REF(imtnotify::INotificationSender, m_notificationSenderCompPtr);
	I_REF(imtbase::IObjectCollection, m_userCollectionCompPtr);
};


} // namespace imtauthgql


