// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauth/ITenantRelationshipProvider.h>
#include <imtclientgql/IServerCredentialProvider.h>
#include <imtclientgql/TClientRequestManagerCompWrap.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Contracts_fwd.h>


namespace imtauthgql
{


/**
	The contracts of the organizations on the server of a product: every command goes to the authorization server, which checks it.
	What this server asks on its own, with no caller, such as for a background task, goes with the token of this server.
*/
class CRemoteContractControllerComp:
			virtual public imtauth::ITenantRelationshipProvider,
			public imtclientgql::TClientRequestManagerCompWrap<sdl::V1_0::imtauth::CContractsGqlHandlerCompBase>
{
public:
	typedef imtclientgql::TClientRequestManagerCompWrap<sdl::V1_0::imtauth::CContractsGqlHandlerCompBase> BaseClass;

	I_BEGIN_COMPONENT(CRemoteContractControllerComp);
		I_REGISTER_INTERFACE(imtauth::ITenantRelationshipProvider);
		I_ASSIGN(m_serverCredentialCompPtr, "ServerCredentialProvider", "Token of this server for the requests without a caller, without it they are refused", false, "ServerCredentialProvider");
	I_END_COMPONENT;

	// reimplemented (imtauth::ITenantRelationshipProvider)
	virtual imtauth::RelatedTenantInfos GetRelatedTenants(const QByteArray& tenantId, const QByteArray& productId, QString* tenantNamePtr = nullptr, bool* isReadPtr = nullptr) const override;
	virtual imtauth::AudienceSharingContracts GetAudienceSharingContracts(const QByteArray& tenantId, const QByteArray& productId, bool* isReadPtr = nullptr) const override;
	virtual imtauth::RelatedTenantInfos GetPersonalShareTargets(
				const QByteArray& userId,
				const QByteArray& productId,
				const QByteArray& contractId = QByteArray(),
				bool* isReadPtr = nullptr) const override;
	virtual bool FilterBoundAudience(
				const QByteArray& tenantId,
				const QByteArray& productId,
				const QByteArray& contractId,
				const QByteArrayList& userIds,
				QByteArrayList& boundUserIds) const override;

protected:
	// reimplemented (sdl::V1_0::imtauth::CContractsGqlHandlerCompBase)
	virtual sdl::V1_0::imtauth::CGetAudienceSharingContractsPayload OnGetAudienceSharingContracts(
				const sdl::V1_0::imtauth::CGetAudienceSharingContractsGqlRequest& getAudienceSharingContractsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetPersonalShareTargetsPayload OnGetPersonalShareTargets(
				const sdl::V1_0::imtauth::CGetPersonalShareTargetsGqlRequest& getPersonalShareTargetsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CFilterBoundAudiencePayload OnFilterBoundAudience(
				const sdl::V1_0::imtauth::CFilterBoundAudienceGqlRequest& filterBoundAudienceRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetContractsPayload OnGetContracts(
				const sdl::V1_0::imtauth::CGetContractsGqlRequest& getContractsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetContractPayload OnGetContract(
				const sdl::V1_0::imtauth::CGetContractGqlRequest& getContractRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetContractEventsPayload OnGetContractEvents(
				const sdl::V1_0::imtauth::CGetContractEventsGqlRequest& getContractEventsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetContractAttachmentPayload OnGetContractAttachment(
				const sdl::V1_0::imtauth::CGetContractAttachmentGqlRequest& getContractAttachmentRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetRelatedTenantsPayload OnGetRelatedTenants(
				const sdl::V1_0::imtauth::CGetRelatedTenantsGqlRequest& getRelatedTenantsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetCounterpartiesPayload OnGetCounterparties(
				const sdl::V1_0::imtauth::CGetCounterpartiesGqlRequest& getCounterpartiesRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetContractPartyCandidatesPayload OnGetContractPartyCandidates(
				const sdl::V1_0::imtauth::CGetContractPartyCandidatesGqlRequest& getContractPartyCandidatesRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetContractAllocationTargetsPayload OnGetContractAllocationTargets(
				const sdl::V1_0::imtauth::CGetContractAllocationTargetsGqlRequest& getContractAllocationTargetsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetContractGrantablePermissionsPayload OnGetContractGrantablePermissions(
				const sdl::V1_0::imtauth::CGetContractGrantablePermissionsGqlRequest& getContractGrantablePermissionsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetContractMembersPayload OnGetContractMembers(
				const sdl::V1_0::imtauth::CGetContractMembersGqlRequest& getContractMembersRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetContractsPayload OnGetMemberContracts(
				const sdl::V1_0::imtauth::CGetMemberContractsGqlRequest& getMemberContractsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CContractCommandPayload OnAnswerContract(
				const sdl::V1_0::imtauth::CAnswerContractGqlRequest& answerContractRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CContractCommandPayload OnRemindContractMembers(
				const sdl::V1_0::imtauth::CRemindContractMembersGqlRequest& remindContractMembersRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetContractAudiencePayload OnGetContractAudience(
				const sdl::V1_0::imtauth::CGetContractAudienceGqlRequest& getContractAudienceRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetContractAudienceCandidatesPayload OnGetContractAudienceCandidates(
				const sdl::V1_0::imtauth::CGetContractAudienceCandidatesGqlRequest& getContractAudienceCandidatesRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CContractAudienceChangePayload OnAddContractAudience(
				const sdl::V1_0::imtauth::CAddContractAudienceGqlRequest& addContractAudienceRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CContractAudienceChangePayload OnImportContractAudience(
				const sdl::V1_0::imtauth::CImportContractAudienceGqlRequest& importContractAudienceRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CContractAudienceChangePayload OnRemoveContractAudience(
				const sdl::V1_0::imtauth::CRemoveContractAudienceGqlRequest& removeContractAudienceRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetMyContractsPayload OnGetMyContracts(
				const sdl::V1_0::imtauth::CGetMyContractsGqlRequest& getMyContractsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetMyContractPayload OnGetMyContract(
				const sdl::V1_0::imtauth::CGetMyContractGqlRequest& getMyContractRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CContractCommandPayload OnAnswerMyContract(
				const sdl::V1_0::imtauth::CAnswerMyContractGqlRequest& answerMyContractRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGiveContractPermissionsToManyPayload OnGiveContractPermissionsToMany(
				const sdl::V1_0::imtauth::CGiveContractPermissionsToManyGqlRequest& giveContractPermissionsToManyRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CContractCommandPayload OnCreateContract(
				const sdl::V1_0::imtauth::CCreateContractGqlRequest& createContractRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CContractCommandPayload OnUpdateContract(
				const sdl::V1_0::imtauth::CUpdateContractGqlRequest& updateContractRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CContractCommandPayload OnAddContractPartyByCode(
				const sdl::V1_0::imtauth::CAddContractPartyByCodeGqlRequest& addContractPartyByCodeRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CContractCommandPayload OnRemoveContract(
				const sdl::V1_0::imtauth::CRemoveContractGqlRequest& removeContractRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CContractCommandPayload OnSubmitContract(
				const sdl::V1_0::imtauth::CSubmitContractGqlRequest& submitContractRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CContractCommandPayload OnCancelContract(
				const sdl::V1_0::imtauth::CCancelContractGqlRequest& cancelContractRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CContractCommandPayload OnRequestContractChanges(
				const sdl::V1_0::imtauth::CRequestContractChangesGqlRequest& requestContractChangesRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CContractCommandPayload OnApproveContract(
				const sdl::V1_0::imtauth::CApproveContractGqlRequest& approveContractRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CContractCommandPayload OnSignContract(
				const sdl::V1_0::imtauth::CSignContractGqlRequest& signContractRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CContractCommandPayload OnDeclineContract(
				const sdl::V1_0::imtauth::CDeclineContractGqlRequest& declineContractRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CContractCommandPayload OnGiveContractNotice(
				const sdl::V1_0::imtauth::CGiveContractNoticeGqlRequest& giveContractNoticeRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CContractCommandPayload OnRevokeContractNotice(
				const sdl::V1_0::imtauth::CRevokeContractNoticeGqlRequest& revokeContractNoticeRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CContractCommandPayload OnGiveContractNonRenewalNotice(
				const sdl::V1_0::imtauth::CGiveContractNonRenewalNoticeGqlRequest& giveContractNonRenewalNoticeRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CContractCommandPayload OnGiveContractPermissions(
				const sdl::V1_0::imtauth::CGiveContractPermissionsGqlRequest& giveContractPermissionsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CContractCommandPayload OnWithdrawContractPermissions(
				const sdl::V1_0::imtauth::CWithdrawContractPermissionsGqlRequest& withdrawContractPermissionsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CContractCommandPayload OnAddContractAttachment(
				const sdl::V1_0::imtauth::CAddContractAttachmentGqlRequest& addContractAttachmentRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CContractCommandPayload OnSetContractPrivateInfo(
				const sdl::V1_0::imtauth::CSetContractPrivateInfoGqlRequest& setContractPrivateInfoRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CContractCommandPayload OnSetContractAllocationGroups(
				const sdl::V1_0::imtauth::CSetContractAllocationGroupsGqlRequest& setContractAllocationGroupsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CContractCommandPayload OnSetContractDocumentDistribution(
				const sdl::V1_0::imtauth::CSetContractDocumentDistributionGqlRequest& setContractDocumentDistributionRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CContractCommandPayload OnAddContractDocumentEvents(
				const sdl::V1_0::imtauth::CAddContractDocumentEventsGqlRequest& addContractDocumentEventsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

private:
	/**
		Signs a request this server makes on its own with its token. A request for a caller stays as it is, an anonymous one
		included: the caller would get the rights of the server.
		\return False if there is neither a caller nor a token, the request has nobody to be answered for then.
	*/
	bool SetServerContext(const QByteArray& productId, imtgql::CGqlRequest& gqlRequest) const;

private:
	I_REF(imtclientgql::IServerCredentialProvider, m_serverCredentialCompPtr);
};


} // namespace imtauthgql


