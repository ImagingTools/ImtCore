// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QtGlobal>

// ImtCore includes
#include <imtauth/IContractManager.h>
#include <imtauth/ITenantManager.h>
#include <imtauth/ITenantMembershipManager.h>
#include <imtauth/IUserContractProposals.h>
#include <imtauth/IUserTenantConnections.h>
#include <imtbase/IObjectCollection.h>
#include <imtnotify/INotificationSender.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/ContractProposals_fwd.h>


namespace imtauthgql
{


/**
	The contracts the users propose to the organizations.
	A signed in user, from wherever it works, proposes a contract to an organization it works in or is connected to,
	reads its proposals and takes a pending one back. The organization reads the proposals it got (Contracts/View),
	declines one or accepts it (Contracts/Edit): the acceptance makes a draft of a contract with people of the
	organization, the user in its list and its acceptance required, which the organization signs as any contract.
	The owner of the organization is told about a new proposal in its inbox until it is answered or withdrawn;
	the user is told about the answer in its personal inbox.
*/
class CContractProposalControllerComp: public sdl::V1_0::imtauth::CContractProposalsGqlHandlerCompBase
{
public:
	typedef sdl::V1_0::imtauth::CContractProposalsGqlHandlerCompBase BaseClass;

	I_BEGIN_COMPONENT(CContractProposalControllerComp);
		I_ASSIGN(m_proposalsCompPtr, "ContractProposals", "Contracts the users propose", true, "ContractProposals");
		I_ASSIGN(m_contractManagerCompPtr, "ContractManager", "Contracts of the organizations, making the draft of an accepted proposal", true, "ContractManager");
		I_ASSIGN(m_contractFactoryCompPtr, "ContractFactory", "Factory of the draft of a contract", true, "ContractInfo");
		I_ASSIGN(m_connectionsCompPtr, "UserConnections", "Connections of the users to the organizations", true, "UserConnections");
		I_ASSIGN(m_tenantManagerCompPtr, "TenantManager", "Organizations", true, "TenantManager");
		I_ASSIGN(m_membershipManagerCompPtr, "MembershipManager", "Members and their permissions in the organizations", true, "TenantMembershipManager");
		I_ASSIGN(m_notificationSenderCompPtr, "NotificationSender", "Notification center that tells about the proposals and their answers", false, "NotificationSender");
		I_ASSIGN(m_userCollectionCompPtr, "UserCollection", "Users: the name of the user who proposes", false, "UserCollection");
	I_END_COMPONENT;

protected:
	// reimplemented (sdl::V1_0::imtauth::CContractProposalsGqlHandlerCompBase)
	virtual sdl::V1_0::imtauth::CGetContractProposalsPayload OnGetMyContractProposals(
				const sdl::V1_0::imtauth::CGetMyContractProposalsGqlRequest& getMyContractProposalsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetContractProposalsPayload OnGetContractProposals(
				const sdl::V1_0::imtauth::CGetContractProposalsGqlRequest& getContractProposalsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetContractProposalPayload OnGetContractProposal(
				const sdl::V1_0::imtauth::CGetContractProposalGqlRequest& getContractProposalRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CContractProposalPayload OnProposeContract(
				const sdl::V1_0::imtauth::CProposeContractGqlRequest& proposeContractRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CContractProposalCommandPayload OnWithdrawContractProposal(
				const sdl::V1_0::imtauth::CWithdrawContractProposalGqlRequest& withdrawContractProposalRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CContractProposalCommandPayload OnAcceptContractProposal(
				const sdl::V1_0::imtauth::CAcceptContractProposalGqlRequest& acceptContractProposalRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CContractProposalCommandPayload OnDeclineContractProposal(
				const sdl::V1_0::imtauth::CDeclineContractProposalGqlRequest& declineContractProposalRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

private:
	/**
		The signed in user.
		\return False, with the reason, when nobody is signed in.
	*/
	bool ReadUser(const ::imtgql::CGqlRequest& gqlRequest, QByteArray& userId, QString& errorMessage) const;

	/**
		The caller handles the contracts of the organization with the permission; the actor acts for it.
	*/
	bool CheckAccess(
				const ::imtgql::CGqlRequest& gqlRequest,
				const QByteArray& tenantId,
				const QByteArray& permission,
				imtauth::ContractActor& actor,
				QString& errorMessage) const;

	/**
		A pending proposal of the organization in the product of the actor.
		\return False, with the reason, when there is none: one of another organization is not told of.
	*/
	bool ReadPendingProposal(
				const QByteArray& proposalId,
				const imtauth::ContractActor& actor,
				imtauth::UserContractProposal& proposal,
				QString& errorMessage) const;

	/**
		The user works in the organization or is connected to it: it may be one of the users of its contracts.
		\return False if it could not be read.
	*/
	bool IsKnownTo(const QByteArray& userId, const QByteArray& tenantId, bool& isKnown) const;

	/**
		Tell the owner of the organization about a new proposal.
	*/
	void NotifyProposed(const imtauth::UserContractProposal& proposal) const;

	/**
		The proposal is closed: its notification leaves the inbox of the organization, and the user learns an answer.
	*/
	void NotifyClosed(const imtauth::UserContractProposal& proposal, imtauth::UserContractProposal::Status status) const;

private:
	I_REF(imtauth::IUserContractProposals, m_proposalsCompPtr);
	I_REF(imtauth::IContractManager, m_contractManagerCompPtr);
	I_FACT(imtauth::IContractInfo, m_contractFactoryCompPtr);
	I_REF(imtauth::IUserTenantConnections, m_connectionsCompPtr);
	I_REF(imtauth::ITenantManager, m_tenantManagerCompPtr);
	I_REF(imtauth::ITenantMembershipManager, m_membershipManagerCompPtr);
	I_REF(imtnotify::INotificationSender, m_notificationSenderCompPtr);
	I_REF(imtbase::IObjectCollection, m_userCollectionCompPtr);
};


} // namespace imtauthgql


