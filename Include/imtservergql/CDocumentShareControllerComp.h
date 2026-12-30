// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauth/IContractDocumentJournal.h>
#include <imtauth/IDocumentShareManager.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/DocumentShares_fwd.h>


namespace imtservergql
{


/**
	GraphQL controller for the document shares of the requesting organization across all collections.
	The owner organization lists its outgoing shares, changes their terms and removes them; the target organization
	lists its incoming shares, accepts or declines them and decides who of it sees them.
*/
class CDocumentShareControllerComp: public sdl::V1_0::imtbase::CDocumentSharesGqlHandlerCompBase
{
public:
	typedef sdl::V1_0::imtbase::CDocumentSharesGqlHandlerCompBase BaseClass;

	I_BEGIN_COMPONENT(CDocumentShareControllerComp);
		I_ASSIGN(m_documentShareManagerCompPtr, "DocumentShareManager", "Manager of the document shares", true, "DocumentShareManager");
		I_ASSIGN(m_contractDocumentJournalCompPtr, "ContractDocumentJournal", "Journal of the contracts told what is done to the shared documents", false, "ContractDocumentJournal");
	I_END_COMPONENT;

protected:
	// reimplemented (imtservergql::CPermissibleGqlRequestHandlerComp)
	virtual bool CheckPermissions(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const override;

	// reimplemented (sdl::V1_0::imtbase::CDocumentSharesGqlHandlerCompBase)
	virtual sdl::V1_0::imtbase::CGetOrganizationDocumentSharesPayload OnGetOrganizationDocumentShares(
				const sdl::V1_0::imtbase::CGetOrganizationDocumentSharesGqlRequest& getOrganizationDocumentSharesRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CSetDocumentSharesStatusPayload OnSetDocumentSharesStatus(
				const sdl::V1_0::imtbase::CSetDocumentSharesStatusGqlRequest& setDocumentSharesStatusRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CSetDocumentShareGroupsPayload OnSetDocumentShareGroups(
				const sdl::V1_0::imtbase::CSetDocumentShareGroupsGqlRequest& setDocumentShareGroupsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CSetDocumentShareDistributionPayload OnSetDocumentShareDistribution(
				const sdl::V1_0::imtbase::CSetDocumentShareDistributionGqlRequest& setDocumentShareDistributionRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CUpdateDocumentSharesPayload OnUpdateDocumentShares(
				const sdl::V1_0::imtbase::CUpdateDocumentSharesGqlRequest& updateDocumentSharesRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CRemoveOrganizationDocumentSharesPayload OnRemoveOrganizationDocumentShares(
				const sdl::V1_0::imtbase::CRemoveOrganizationDocumentSharesGqlRequest& removeOrganizationDocumentSharesRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

private:
	enum ShareSide
	{
		SSI_OWNER,
		SSI_TARGET
	};

	/**
		Check that every share belongs to the requesting organization on the given side.
	*/
	bool CheckShareSide(const imtgql::CGqlRequest& gqlRequest, const QByteArrayList& shareIds, ShareSide side, QString& errorMessage) const;
	/**
		The stored shares of the ids, for the journal.
	*/
	imtauth::DocumentShares GetShares(const QByteArrayList& shareIds) const;

private:
	I_REF(imtauth::IDocumentShareManager, m_documentShareManagerCompPtr);
	I_REF(imtauth::IContractDocumentJournal, m_contractDocumentJournalCompPtr);
};


} // namespace imtservergql


