// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtclientgql/TClientRequestManagerCompWrap.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/ContractProposals_fwd.h>


namespace imtauthgql
{


/**
	The contracts the users propose to the organizations on the server of a product, kept by the authorization server.
*/
class CRemoteContractProposalControllerComp: public imtclientgql::TClientRequestManagerCompWrap<sdl::V1_0::imtauth::CContractProposalsGqlHandlerCompBase>
{
public:
	typedef imtclientgql::TClientRequestManagerCompWrap<sdl::V1_0::imtauth::CContractProposalsGqlHandlerCompBase> BaseClass;

	I_BEGIN_COMPONENT(CRemoteContractProposalControllerComp);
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
};


} // namespace imtauthgql


