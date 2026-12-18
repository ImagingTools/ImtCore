// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <functional>

// ACF includes
#include <iqt/ITranslationManager.h>

// ImtCore includes
#include <imtauth/ContractState.h>
#include <imtauth/IContractManager.h>
#include <imtauth/IContractPartyCandidateProvider.h>
#include <imtauth/ICounterpartyProvider.h>
#include <imtauth/IPartyRoleCatalog.h>
#include <imtauth/ITenantConnectionRequestManager.h>
#include <imtauth/ITenantManager.h>
#include <imtauth/ITenantMembershipManager.h>
#include <imtauth/ITenantRelationshipProvider.h>
#include <imtchat/IAttachmentStorage.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Contracts_fwd.h>


namespace imtauthgql
{


/**
	The contracts of the organizations: a command acts on behalf of the organization of the session, which holds
	the permission of the command and is a party of the contract.
*/
class CContractControllerComp: public sdl::V1_0::imtauth::CContractsGqlHandlerCompBase
{
public:
	typedef sdl::V1_0::imtauth::CContractsGqlHandlerCompBase BaseClass;

	I_BEGIN_COMPONENT(CContractControllerComp);
		I_ASSIGN(m_contractManagerCompPtr, "ContractManager", "Contracts of the organizations", true, "ContractManager");
		I_ASSIGN(m_contractFactoryCompPtr, "ContractFactory", "Factory of the draft of a contract", true, "ContractInfo");
		I_ASSIGN(m_tenantManagerCompPtr, "TenantManager", "Organizations", true, "TenantManager");
		I_ASSIGN(m_membershipManagerCompPtr, "MembershipManager", "Members and their permissions in the organizations", true, "TenantMembershipManager");
		I_ASSIGN(m_relationshipProviderCompPtr, "RelationshipProvider", "Organizations linked by the contracts", true, "RelationshipProvider");
		I_ASSIGN(m_connectionManagerCompPtr, "ConnectionManager", "Address books of the organizations", true, "TenantConnectionRequestManager");
		I_ASSIGN(m_partyCandidateProviderCompPtr, "PartyCandidateProvider", "Candidates for the parties searched in the database; without it they are collected from the address book and every contract of the organization", false, "PartyCandidateProvider");
		I_ASSIGN(m_contractAudienceCompPtr, "ContractAudience", "The users the contracts with people address; without it the lists cannot be read", false, "ContractAudience");
		I_ASSIGN(m_counterpartyProviderCompPtr, "CounterpartyProvider", "Counterparties counted in the database; without it they are collected from every contract of the organization", false, "CounterpartyProvider");
		I_ASSIGN(m_roleCatalogCompPtr, "PartyRoleCatalog", "Roles of the parties, the system ones translated", true, "PartyRoleCatalog");
		I_ASSIGN(m_attachmentStorageCompPtr, "AttachmentStorage", "Files of the attachments", true, "AttachmentStorage");
		I_ASSIGN(m_translationManagerCompPtr, "TranslationManager", "Translations of the names of the system roles", false, "TranslationManager");
		I_ASSIGN(m_maxAttachmentSizeAttrPtr, "MaxAttachmentSize", "Largest file of an attachment in bytes", true, 20 * 1024 * 1024);
	I_END_COMPONENT;

protected:
	// reimplemented (sdl::V1_0::imtauth::CContractsGqlHandlerCompBase)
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
	virtual sdl::V1_0::imtauth::CGetContractPartyCandidatesPayload OnGetContractPartyCandidates(
				const sdl::V1_0::imtauth::CGetContractPartyCandidatesGqlRequest& getContractPartyCandidatesRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CGetCounterpartiesPayload OnGetCounterparties(
				const sdl::V1_0::imtauth::CGetCounterpartiesGqlRequest& getCounterpartiesRequest,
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
	virtual sdl::V1_0::imtauth::CGiveContractPermissionsToManyPayload OnGiveContractPermissionsToMany(
				const sdl::V1_0::imtauth::CGiveContractPermissionsToManyGqlRequest& giveContractPermissionsToManyRequest,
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

private:
	/**
		The organization of the session holds the permission of the command, and the user acts for it.
		An empty permission lets any member of the organization act: the command checks the rest.
	*/
	bool CheckAccess(
				const ::imtgql::CGqlRequest& gqlRequest,
				const QByteArray& tenantId,
				const QByteArray& permission,
				imtauth::ContractActor& actor,
				QString& errorMessage) const;

	typedef std::function<bool(const imtauth::ContractActor& actor, QString& errorMessage)> ContractCommand;

	/**
		Check the access, run the command and answer with the new revision.
	*/
	sdl::V1_0::imtauth::CContractCommandPayload RunCommand(
				const ::imtgql::CGqlRequest& gqlRequest,
				const QByteArray& tenantId,
				const QByteArray& contractId,
				const QByteArray& permission,
				const ContractCommand& command) const;

	/**
		The contract the organization takes part in, as it sees it; null when it is no party.
	*/
	imtauth::IContractInfoUniquePtr ReadPartyContract(const QByteArray& contractId, const QByteArray& tenantId, const QByteArray& productId) const;

	/**
		A group party gets permissions only from a user who may also change the groups of the organization.
	*/
	bool CheckGroupGranteeAccess(
				const ::imtgql::CGqlRequest& gqlRequest,
				const QByteArray& tenantId,
				const imtauth::IContractInfo& contract,
				const QByteArray& granteeTenantId,
				QString& errorMessage) const;

	/**
		The internal contract binds a group of the user, as GetMemberContracts tells.
	*/
	bool IsMemberContract(const imtauth::ContractInfoList& memberContracts, const QByteArray& contractId) const;

	/**
		The contract asks the user for an answer: it needs the personal acceptance, or it addresses the user, who may refuse it.
		\return False when the list of the contract could not be read.
	*/
	bool IsAnswerAsked(const imtauth::IContractInfo& contract, const QByteArray& userId, bool& isAsked) const;

	/**
		The signed in user of the request acting for itself: the organization of the actor is left empty.
		\return False when nobody is signed in.
	*/
	bool ReadUserActor(const ::imtgql::CGqlRequest& gqlRequest, imtauth::ContractActor& actor, QString& errorMessage) const;

	/**
		A contract of the signed in user (IContractProvider::ListUserContracts), from any organization; the actor acts in
		the organization of the contract.
	*/
	imtauth::IContractInfoUniquePtr ReadMyContract(
				const ::imtgql::CGqlRequest& gqlRequest,
				const QByteArray& contractId,
				imtauth::ContractActor& actor,
				imtauth::UserContract& userContract,
				QString& errorMessage) const;

	/**
		The contract with a list of users of the organization, as the manager of the organization sees it.
	*/
	imtauth::IContractInfoUniquePtr ReadAudienceContract(const QByteArray& contractId, const QByteArray& tenantId, const QByteArray& productId, QString& errorMessage) const;

	typedef std::function<bool(const imtauth::ContractActor& actor, imtauth::ContractAudienceChange& change, QString& errorMessage)> AudienceCommand;

	/**
		Run a change of the list of a contract by a user who may edit the contracts.
	*/
	sdl::V1_0::imtauth::CContractAudienceChangePayload RunAudienceCommand(
				const ::imtgql::CGqlRequest& gqlRequest,
				const QByteArray& tenantId,
				const AudienceCommand& command) const;

	/**
		The answer of the user to an internal contract, and whether the user keeps a superseded contract meanwhile.
		\return False when it could not be read.
	*/

	bool CreateDraft(const sdl::V1_0::imtauth::CContractDraftInput& input, imtauth::IContractInfo& draft, QString& errorMessage) const;
	sdl::V1_0::imtauth::CContract CreateContractData(const imtauth::IContractInfo& contract, const QByteArray& languageId, bool termsOnly) const;
	sdl::V1_0::imtauth::CContractListItem CreateListItem(const imtauth::IContractInfo& contract, const QByteArray& tenantId) const;
	// The row of a contract in the list of the user
	sdl::V1_0::imtauth::CMyContract CreateMyContract(
				const imtauth::IContractInfo& contract,
				const imtauth::UserContract& userContract,
				bool isAnswerAsked) const;
	QString GetRoleName(const QByteArray& roleId, const QString& storedName, const QByteArray& languageId) const;

	/**
		Which parties of the contracts are listed for the permissions of the organization: all parts must match.
	*/
	struct AllocationTargetFilter
	{
		/// A part of the number or the name of the contract, of the name of the party or of its role
		QString text;
		bool onlyNotGiven = false;
	};

	/**
		A party of a contract the organization may give permissions to now.
	*/
	struct AllocationTargetRow
	{
		QByteArray contractId;
		QString number;
		QString name;
		int state = 0;
		QByteArray granteeTenantId;
		QString granteeName;
		QByteArray granteeRoleId;
		QString granteeRoleName;
		/// The party received the template already
		bool isGiven = false;
	};

	static AllocationTargetFilter ReadTargetFilter(const istd::TNullableValue<sdl::V1_0::imtauth::CContractAllocationTargetFilter>& input);

	/**
		The candidates for the parties without the provider of the database: the address book and every contract of the
		organization are read, then searched and cut here.
	*/
	bool CollectPartyCandidates(const imtauth::ContractPartyCandidateListRequest& request, imtauth::ContractPartyCandidatePage& page) const;

	/**
		The counterparties without the provider of the database: every contract of the organization is read, then the other
		organizations are counted, searched and cut here, by the state computed now.
	*/
	bool CollectCounterparties(const imtauth::CounterpartyListRequest& request, imtauth::CounterpartyPage& page) const;

	/**
		The parties the organization of the actor may give permissions to now in the contracts of its product,
		sorted by the number of the contract and the name of the party.
	*/
	bool CollectAllocationTargets(
				const imtauth::ContractActor& actor,
				const QByteArray& templateRoleId,
				const AllocationTargetFilter& filter,
				const QByteArray& languageId,
				QList<AllocationTargetRow>& rows,
				QString& errorMessage) const;

private:
	I_REF(imtauth::IContractManager, m_contractManagerCompPtr);
	I_FACT(imtauth::IContractInfo, m_contractFactoryCompPtr);
	I_REF(imtauth::ITenantManager, m_tenantManagerCompPtr);
	I_REF(imtauth::ITenantMembershipManager, m_membershipManagerCompPtr);
	I_REF(imtauth::ITenantRelationshipProvider, m_relationshipProviderCompPtr);
	I_REF(imtauth::ITenantConnectionRequestManager, m_connectionManagerCompPtr);
	I_REF(imtauth::IContractPartyCandidateProvider, m_partyCandidateProviderCompPtr);
	I_REF(imtauth::ICounterpartyProvider, m_counterpartyProviderCompPtr);
	I_REF(imtauth::IContractAudience, m_contractAudienceCompPtr);
	I_REF(imtauth::IPartyRoleCatalog, m_roleCatalogCompPtr);
	I_REF(imtchat::IAttachmentStorage, m_attachmentStorageCompPtr);
	I_REF(iqt::ITranslationManager, m_translationManagerCompPtr);
	I_ATTR(int, m_maxAttachmentSizeAttrPtr);
};


} // namespace imtauthgql


