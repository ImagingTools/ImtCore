// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CRemoteContractProposalControllerComp.h>


// ImtCore includes
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/ContractProposals.h>


namespace imtauthgql
{


// protected methods

// reimplemented (sdl::V1_0::imtauth::CContractProposalsGqlHandlerCompBase)

sdl::V1_0::imtauth::CGetContractProposalsPayload CRemoteContractProposalControllerComp::OnGetMyContractProposals(
			const sdl::V1_0::imtauth::CGetMyContractProposalsGqlRequest& /*getMyContractProposalsRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CGetContractProposalsPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CGetContractProposalsPayload CRemoteContractProposalControllerComp::OnGetContractProposals(
			const sdl::V1_0::imtauth::CGetContractProposalsGqlRequest& /*getContractProposalsRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CGetContractProposalsPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CGetContractProposalPayload CRemoteContractProposalControllerComp::OnGetContractProposal(
			const sdl::V1_0::imtauth::CGetContractProposalGqlRequest& /*getContractProposalRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CGetContractProposalPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CContractProposalPayload CRemoteContractProposalControllerComp::OnProposeContract(
			const sdl::V1_0::imtauth::CProposeContractGqlRequest& /*proposeContractRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CContractProposalPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CContractProposalCommandPayload CRemoteContractProposalControllerComp::OnWithdrawContractProposal(
			const sdl::V1_0::imtauth::CWithdrawContractProposalGqlRequest& /*withdrawContractProposalRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CContractProposalCommandPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CContractProposalCommandPayload CRemoteContractProposalControllerComp::OnAcceptContractProposal(
			const sdl::V1_0::imtauth::CAcceptContractProposalGqlRequest& /*acceptContractProposalRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CContractProposalCommandPayload>(gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CContractProposalCommandPayload CRemoteContractProposalControllerComp::OnDeclineContractProposal(
			const sdl::V1_0::imtauth::CDeclineContractProposalGqlRequest& /*declineContractProposalRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return SendModelRequest<sdl::V1_0::imtauth::CContractProposalCommandPayload>(gqlRequest, errorMessage);
}


} // namespace imtauthgql


