// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QCache>
#include <QtCore/QHash>
#include <QtCore/QMutex>
#include <QtCore/QSet>
#include <QtCore/QVariantMap>

// STL includes
#include <functional>
#include <vector>

// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <iprm/CParamsSet.h>

// ImtCore includes
#include <imtauth/CContractManagerMembersComp.h>
#include <imtauth/IContractManager.h>
#include <imtauth/IContractTypeCatalog.h>
#include <imtauth/IPartyRoleCatalog.h>
#include <imtauth/ITenantConnectionRequestManager.h>
#include <imtauth/ITenantDirectory.h>
#include <imtauth/ITenantEntityBindingManager.h>
#include <imtauth/ITenantMembershipManager.h>
#include <imtauth/ITenantManager.h>
#include <imtbase/IObjectCollection.h>


namespace imtauth
{


/**
	The contracts of the organizations in three collections: the contracts, the records of the parties and the journal.
	It is the only writer of them, so it keeps what it read until it writes it again.
*/
class CContractManagerComp:
			public CContractManagerMembersComp,
			virtual public IContractManager
{
public:
	typedef CContractManagerMembersComp BaseClass;

	I_BEGIN_COMPONENT(CContractManagerComp);
		I_REGISTER_INTERFACE(IContractManager);
		I_REGISTER_INTERFACE(IContractProvider);
		I_ASSIGN(m_contractCollectionCompPtr, "ContractCollection", "Contracts", true, "ContractCollection");
		I_ASSIGN(m_contractFactoryCompPtr, "ContractFactory", "Factory of a contract", true, "ContractInfo");
		I_ASSIGN(m_privateCollectionCompPtr, "PrivateInfoCollection", "Records the parties keep for themselves", true, "ContractPartyPrivateCollection");
		I_ASSIGN(m_privateFactoryCompPtr, "PrivateInfoFactory", "Factory of a record of a party", true, "ContractPartyPrivateInfo");
		I_ASSIGN(m_eventCollectionCompPtr, "EventCollection", "Journals of the contracts", true, "ContractEventCollection");
		I_ASSIGN(m_eventFactoryCompPtr, "EventFactory", "Factory of an entry of a journal", true, "ContractEventInfo");
		I_ASSIGN(m_tenantManagerCompPtr, "TenantManager", "Organizations: names and the permissions they may give", true, "TenantManager");
		I_ASSIGN(m_roleCatalogCompPtr, "PartyRoleCatalog", "Roles of the parties", true, "PartyRoleCatalog");
		I_ASSIGN(m_typeCatalogCompPtr, "ContractTypeCatalog", "Types of the contracts", true, "ContractTypeCatalog");
		I_ASSIGN(m_connectionManagerCompPtr, "ConnectionManager", "Address books and connection codes of the organizations", true, "TenantConnectionRequestManager");
		I_ASSIGN(m_directoryCompPtr, "TenantDirectory", "Organizations that accept contracts of unknown ones", true, "TenantDirectory");
		I_ASSIGN(m_membershipManagerCompPtr, "MembershipManager", "Members of the organizations: who may be responsible for a contract", true, "TenantMembershipManager");
		I_ASSIGN(m_invitationLimitAttrPtr, "UnknownInvitationsPerHour", "Organizations outside of its address book an organization invites into contracts per hour", true, 30);
		I_ASSIGN(m_cacheSizeAttrPtr, "CacheSize", "Contracts, records of the parties and answers of the users kept in memory, each; the lists of the contracts of the organizations keep up to 100 times as many IDs", true, 10000);
	I_END_COMPONENT;

	// reimplemented (imtauth::IContractProvider)
	virtual IContractInfoUniquePtr GetContract(const QByteArray& contractId) const override;
	virtual ContractInfoList GetContractsOfParty(const QByteArray& tenantId, const QByteArray& productId, bool* isReadPtr = nullptr) const override;
	virtual ContractInfoList GetUnendedContractsOfParty(const QByteArray& tenantId, const QByteArray& productId, bool* isReadPtr = nullptr) const override;
	virtual ContractInfoList GetAudienceContracts(const QByteArray& tenantId, const QByteArray& productId, bool* isReadPtr = nullptr) const override;
	virtual ContractInfoList GetContractsEndingWithin(int days, QByteArray& cursor, int count, bool* isReadPtr = nullptr) const override;
	virtual ContractInfoList GetOfferingContracts(
				const QByteArrayList& initiatorTenantIds,
				const QByteArrayList& partyIds,
				bool* isReadPtr = nullptr) const override;
	virtual QByteArrayList GetOfferingContractIds(
				const QByteArrayList& initiatorTenantIds,
				const QByteArrayList& userIds = QByteArrayList(),
				bool* isReadPtr = nullptr) const override;
	virtual bool ListContracts(const ContractListRequest& request, ContractListPage& page) const override;
	virtual bool ListUserContracts(const UserContractListRequest& request, UserContractPage& page) const override;
	virtual ContractInfoList GetContractsGivingTo(
				const QByteArrayList& granteeTenantIds,
				const QByteArray& grantorTenantId,
				const QByteArray& productId,
				bool* isReadPtr = nullptr) const override;
	virtual QByteArrayList GetEndedGroupContractIds(bool* isReadPtr = nullptr) const override;
	virtual IContractPartyPrivateInfoUniquePtr GetPrivateInfo(const QByteArray& contractId, const QByteArray& tenantId) const override;
	virtual bool ListEvents(const ContractEventListRequest& request, ContractEventPage& page) const override;
	virtual IContractMemberAcceptanceUniquePtr GetMemberAcceptance(const QByteArray& contractId, const QByteArray& userId, bool* isReadPtr = nullptr) const override;
	virtual ContractMemberAcceptanceList GetMemberAcceptances(const QByteArray& contractId, const QByteArrayList& userIds, bool* isReadPtr = nullptr) const override;
	virtual bool GetContractMembers(const QByteArray& contractId, ContractMembers& members) const override;
	virtual bool ListContractMembers(const ContractMemberListRequest& request, ContractMemberPage& page) const override;
	virtual bool FilterContractMembers(const QByteArray& contractId, const QByteArrayList& userIds, QByteArrayList& memberIds) const override;
	virtual ContractInfoList GetMemberContracts(const QByteArray& userId, const QByteArray& tenantId, const QByteArray& productId, bool* isReadPtr = nullptr) const override;

	// reimplemented (imtauth::IContractManager)
	virtual QByteArray CreateContract(const ContractActor& actor, const IContractInfo& draft, QString& errorMessage) override;
	virtual QMutex& GetPartnerSetupMutex() override;
	virtual QByteArray ConcludePartnerContract(
				const ContractActor& actor,
				const IContractInfo& draft,
				const QByteArray& partnerTenantId,
				const ContractSignatureRequest& partnerSignature,
				QString& errorMessage) override;
	virtual bool UpdateContract(const ContractActor& actor, const IContractInfo& draft, int expectedRevision, QString& errorMessage) override;
	virtual bool AddPartyByCode(
				const ContractActor& actor,
				const QByteArray& contractId,
				int expectedRevision,
				const QString& connectionCode,
				const QByteArray& roleId,
				QString& errorMessage) override;
	virtual bool RemoveContract(const ContractActor& actor, const QByteArray& contractId, QString& errorMessage) override;
	virtual bool SubmitContract(const ContractActor& actor, const QByteArray& contractId, int expectedRevision, QString& errorMessage) override;
	virtual bool CancelContract(const ContractActor& actor, const QByteArray& contractId, const QString& reason, QString& errorMessage) override;
	virtual bool RequestChanges(const ContractActor& actor, const QByteArray& contractId, int expectedRevision, const QString& comment, QString& errorMessage) override;
	virtual bool ApproveContract(const ContractActor& actor, const QByteArray& contractId, int expectedRevision, QString& errorMessage) override;
	virtual bool SignContract(
				const ContractActor& actor,
				const QByteArray& contractId,
				int expectedRevision,
				const ContractSignatureRequest& signature,
				QString& errorMessage) override;
	virtual bool DeclineContract(const ContractActor& actor, const QByteArray& contractId, const QString& comment, QString& errorMessage) override;
	virtual bool AnswerContract(
				const ContractActor& actor,
				const QByteArray& contractId,
				int expectedRevision,
				bool isAccepted,
				const QString& comment,
				QString& errorMessage) override;
	virtual bool RemindContractMembers(const ContractActor& actor, const QByteArray& contractId, QString& errorMessage) override;
	virtual bool AddContractAudience(const ContractActor& actor, const ContractAudienceAddRequest& request, ContractAudienceChange& change, QString& errorMessage) override;
	virtual bool RemoveContractAudience(
				const ContractActor& actor,
				const QByteArray& contractId,
				const QByteArrayList& userIds,
				ContractAudienceChange& change,
				QString& errorMessage) override;
	virtual bool OfferTermsToMember(const QByteArray& userId) override;
	virtual bool OfferTermsOfGroup(const QByteArray& groupId) override;
	virtual void NotifyContractAudienceChanged(const QByteArray& tenantId, const QByteArrayList& userIds) override;
	virtual bool GiveNotice(const ContractActor& actor, const QByteArray& contractId, const QString& reason, bool isImmediate, QString& errorMessage) override;
	virtual bool RevokeNotice(const ContractActor& actor, const QByteArray& contractId, QString& errorMessage) override;
	virtual bool GiveNonRenewalNotice(const ContractActor& actor, const QByteArray& contractId, QString& errorMessage) override;
	virtual bool GiveAllocation(const ContractActor& actor, const QByteArray& contractId, const IContractInfo::Allocation& allocation, QString& errorMessage) override;
	virtual bool GiveAllocations(
				const ContractActor& actor,
				const IContractInfo::Allocation& allocation,
				const ContractAllocationTargets& targets,
				ContractAllocationResults& results,
				QString& errorMessage) override;
	virtual bool ApplyRoleTemplate(const ContractActor& actor, const QByteArray& roleId, ContractAllocationResults& results, QString& errorMessage) override;
	virtual bool GetGrantableRoles(
				const ContractActor& actor,
				ContractGrantableRoles& roles,
				QString& errorMessage,
				const QByteArrayList* roleIdsPtr = nullptr) const override;
	virtual bool GetGrantablePermissions(const ContractActor& actor, QByteArrayList& permissionIds, QString& errorMessage) const override;
	virtual bool WithdrawAllocation(const ContractActor& actor, const QByteArray& contractId, const QByteArray& allocationId, QString& errorMessage) override;
	virtual bool AddAttachment(
				const ContractActor& actor,
				const QByteArray& contractId,
				const IContractInfo::Attachment& attachment,
				bool isInternal,
				QString& errorMessage) override;
	virtual bool SetPrivateInfo(const ContractActor& actor, const QByteArray& contractId, const ContractPrivateInfoUpdate& update, QString& errorMessage) override;
	virtual bool RecordDocumentEvents(const QByteArray& productId, const ContractDocumentEvents& events, QString& errorMessage, bool* isRetryablePtr = nullptr) override;
	virtual bool SetDocumentDistribution(
				const ContractActor& actor,
				const QByteArray& contractId,
				int distributionMode,
				const QByteArrayList& groupIds,
				QString& errorMessage) override;
	virtual bool SetAllocationGroups(
				const ContractActor& actor,
				const QByteArray& contractId,
				const QByteArray& allocationId,
				const QByteArrayList& groupIds,
				QString& errorMessage) override;
	virtual bool SetReceivedGroups(
				const ContractActor& actor,
				const QByteArray& contractId,
				const QByteArray& allocationId,
				bool isInherited,
				const QByteArrayList& groupIds,
				QString& errorMessage) override;
	virtual bool RecordReminder(const QByteArray& contractId, const QByteArray& tenantId, const QByteArray& reminderKey) override;
	virtual bool AnnounceTimeChanges(const QDateTime& from, const QDateTime& to) override;
	virtual bool ChangeNextContractsUnderFrameworks() override;

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;

private:
	/**
		An entry of the journal to store with a change.
	*/
	struct JournalEntry
	{
		IContractEventInfo::EventType type = IContractEventInfo::ET_UPDATED;
		QByteArray tenantId;
		QByteArray userId;
		QString userName;
		QString comment;
		QByteArray subjectId;
		bool isPrivate = false;
	};

	/**
		What a change of a contract announces: the entries of the journal and the events for the other organizations.
	*/
	struct ChangeRecord
	{
		QList<JournalEntry> journal;
		QList<QVariantMap> events;
		bool isConcluded = false;
		// Unknown organizations the change invites: counted once it is stored
		int unknownInvitations = 0;
	};

	/// Prepare the same transitions for individual commands and for the single write of a partner contract.
	IContractInfoUniquePtr PrepareDraft(const ContractActor& actor, const IContractInfo& draft, const QByteArray& contractId, QString& errorMessage);
	bool PrepareSubmission(const ContractActor& actor, IContractInfo& contract, int expectedRevision, ChangeRecord& record, QString& error);
	bool ApplySignature(
				const ContractActor& actor,
				IContractInfo& contract,
				int expectedRevision,
				const ContractSignatureRequest& signature,
				ChangeRecord& record,
				QString& error);

	typedef std::function<bool(IContractInfo& contract, ChangeRecord& record, QString& errorMessage)> ContractChange;

	/**
		Read the contract, check that the organization of the actor is a party, change it, store it and announce the change.
	*/
	bool ChangeContract(const ContractActor& actor, const QByteArray& contractId, const ContractChange& change, QString& errorMessage);

	IContractInfoUniquePtr CopyContract(const IContractInfo& contract) const;
	IContractInfoUniquePtr ReadContract(const QByteArray& contractId) const;
	/**
		The contracts of the IDs in their order: the ones in the cache are copied, the others read from an SQL collection
		with one query for each portion. A contract that could not be read is null and makes \a isRead false.
	*/
	std::vector<IContractInfoUniquePtr> ReadContracts(const QByteArrayList& contractIds, bool& isRead) const;

	/**
		The contracts whose state stored with them is one of the states, narrowed by the filter, that are in one of the
		states now: time may have ended a contract since its last change.
	*/
	/**
		The contracts in the states now that the filter selects by their stored state.
		\param cursorPtr	[optional, in, out] Only a portion of \a count contracts by their IDs after this one; set to the
							last ID of the portion, empty when no portion follows.
	*/
	ContractInfoList ReadContractsInStates(const QList<int>& states, iprm::CParamsSet& filterParams, bool* isReadPtr, QByteArray* cursorPtr = nullptr, int count = -1) const;
	bool StoreContract(const IContractInfo& contract, bool isNew);
	IContractPartyPrivateInfoUniquePtr ReadPrivateInfo(const QByteArray& contractId, const QByteArray& tenantId) const;
	bool StorePrivateInfo(const IContractPartyPrivateInfo& privateInfo);
	void Announce(const IContractInfo& contract, const ChangeRecord& record);
	/// \return The events of the change, to be published
	QList<QVariantMap> WriteJournal(const IContractInfo& contract, const ChangeRecord& record) const;

	/**
		Take the terms, the parties and the links of the draft into the contract.
		A party new to the contract must be known to the initiator.
	*/
	bool ApplyDraft(const IContractInfo& draft, IContractInfo& contract, QString& errorMessage) const;

	/**
		Links a party added by the server as the type links its parties: with the center of a star, or with every other party.
	*/
	void AddSchemeLinks(IContractInfo& contract, const QByteArray& tenantId) const;
	bool CheckStructure(const IContractInfo& contract, QString& errorMessage) const;
	bool CheckSendable(const IContractInfo& contract, QString& errorMessage) const;
	bool CheckReferences(const IContractInfo& contract, QString& errorMessage) const;
	/**
		The parties of an internal contract: its initiator and groups of the initiator only.
	*/
	bool CheckInternalParties(const IContractInfo& contract, QString& errorMessage) const;
	/**
		The active members of the initiator in the groups of an internal contract bound at \c time.
	*/
	bool ReadContractMembers(const IContractInfo& contract, const QDateTime& time, ContractMembers& members) const;
	/**
		The groups an internal contract binds at \c time and the scope of its users: the bound groups with every group of
		the organization below them. \c parentGroups gets the parent groups of the groups of the organization.
		\return False when the groups could not be read completely.
	*/
	bool ReadMemberScope(
				const IContractInfo& contract,
				const QDateTime& time,
				QByteArrayList& boundGroupIds,
				QHash<QByteArray, QByteArrayList>& parentGroups,
				ContractGroupMemberScope& scope) const;
	/**
		The bound groups a user put in \c directGroupIds is in, also through a nested group, in their order.
	*/
	static QByteArrayList GetBoundGroupsOf(const QByteArrayList& directGroupIds, const QByteArrayList& boundGroupIds, const QHash<QByteArray, QByteArrayList>& parentGroups);
	/**
		Ask the users of the groups to answer an internal contract that needs it; with \c pendingOnly the ones who did not answer.
	*/
	bool OfferTerms(const IContractInfo& contract, bool pendingOnly, ChangeRecord& record) const;
	/**
		The users of the groups an offer of an internal contract goes to; with \c pendingOnly the ones who did not answer.
		\return False when they could not be read completely.
	*/
	bool ReadOfferedMemberIds(const IContractInfo& contract, bool pendingOnly, QStringList& userIds) const;

	/**
		Offer the terms to the users of the list of the contract who did not answer, an event for each page of them.
		\param isOffered	The users who must answer are offered the terms.
		\param isIncluded	The users the contract binds without an answer are told so: only at the conclusion and when added.
	*/
	bool OfferAudienceTerms(const IContractInfo& contract, bool isOffered, bool isIncluded, ChangeRecord& record) const;

	/**
		Forget the answers of the users taken out of the list of the contract: added again, they answer anew.
		The journal keeps the answers; a user in a group of the contract keeps its answer for the group.
	*/
	void ForgetAudienceAnswers(const IContractInfo& contract, const QByteArrayList& userIds);

	/**
		Read the contract whose list of users the actor changes: a contract with a list, of the organization of the actor,
		not over.
	*/
	IContractInfoUniquePtr ReadAudienceContract(const ContractActor& actor, const QByteArray& contractId, QString& errorMessage) const;
	/**
		An internal contract links its initiator with every group: the links it had stay, so do the permissions given on them.
	*/
	void SetInternalLinks(IContractInfo& contract) const;
	/// The owner, the creator or an active member of the organization
	bool IsTenantUser(const QByteArray& tenantId, const QByteArray& userId) const;
	/**
		The groups belong to the organization: each once, in the order given.
	*/
	bool CheckOrganizationGroups(const QByteArray& tenantId, const QByteArrayList& groupIds, QByteArrayList& checkedGroupIds, QString& errorMessage) const;
	/**
		The organization of the actor chooses the groups getting what it receives in all its contracts of the product;
		the contracts it receives something in are announced as changed.
	*/
	bool SetOrganizationReceivedGroups(const ContractActor& actor, const QByteArrayList& groupIds, QString& errorMessage);
	/**
		What an organization may give in a product: the permissions of the product and the ones it holds.
		Read once for many allocations.
	*/
	struct AllocationScope
	{
		QSet<QByteArray> productPermissions;
		QSet<QByteArray> grantorPermissions;
	};

	bool ReadAllocationScope(const QByteArray& productId, const QByteArray& grantorTenantId, AllocationScope& scope, QString& errorMessage) const;

	/**
		The grantor holds the permissions it gives, and a framework contract it is concluded under gives them too.
	*/
	bool CheckAllocationScope(const IContractInfo& contract, const IContractInfo::Allocation& allocation, const AllocationScope& scope, QString& errorMessage) const;

	/**
		The permissions of the template of a role of the parties of the organization for the product: the ones of the roles
		of the organization it gives, sorted and without repetitions, before they are limited to an allocation scope.
	*/
	bool ReadTemplatePermissions(const QByteArray& roleId, const QByteArray& tenantId, const QByteArray& productId, QByteArrayList& permissionIds, QString& errorMessage) const;

	/**
		The permissions an organization may give in the product, in the order given.
	*/
	static QByteArrayList FilterToScope(const QByteArrayList& permissionIds, const AllocationScope& scope);

	/**
		The allocation the actor gives as it is stored: the permissions of its template or its own ones, sorted.
		False when it gives nothing or ends before it starts.
	*/
	bool PrepareAllocation(const ContractActor& actor, const IContractInfo::Allocation& allocation, IContractInfo::Allocation& prepared, QString& errorMessage) const;

	/**
		Within a change of the contract: the organization of the actor gives the prepared allocation to the party it names.
		\param isUnchangedPtr [optional] Receives true when the same template was given to the party before; nothing is added then.
	*/
	bool AddAllocation(
				const ContractActor& actor,
				IContractInfo& contract,
				ChangeRecord& record,
				const IContractInfo::Allocation& allocation,
				const AllocationScope& scope,
				QByteArray& allocationId,
				QString& errorMessage,
				bool* isUnchangedPtr = nullptr) const;

	/**
		Within the signature of the organization of the actor: the parties linked with it in its roles with a template given by itself receive it.
	*/
	void GiveAutomaticTemplates(const ContractActor& actor, IContractInfo& contract, ChangeRecord& record) const;

	/**
		A party gives and takes back its permissions until the contract ends, unless it declined or left it.
	*/
	bool CanPartyChangeAllocations(const IContractInfo& contract, const QByteArray& tenantId, QString& errorMessage) const;
	/// The terms changed: a sent contract is reviewed again, every approval and signature ends
	void RestartReview(IContractInfo& contract) const;
	/// The last signature was given: the contract is concluded
	bool Conclude(IContractInfo& contract, ChangeRecord& record, QString& errorMessage);
	/// After the concluded contract was stored: it replaces the contracts it supersedes, its parties get connected
	void CompleteConclusion(const IContractInfo& contract);
	/**
		The ends of the framework contract of the contract, or of the replacement of it, by its parties.
		\return False without a framework contract.
	*/
	bool ReadFrameworkEnds(const IContractInfo& contract, const QDateTime& now, QHash<QByteArray, QDateTime>& ends, QString& frameworkName) const;
	/**
		A contract under a framework ends with it: the parties leave a contract concluded for a longer time then.
	*/
	bool ApplyFrameworkEnd(IContractInfo& contract, QString& errorMessage) const;
	/**
		Note in the contract the parties whose end changed since \a previous, if contracts are under it.
		\param isConcluded	The contract replaces the ones it supersedes: their ends are compared too.
		\return False when a replaced contract could not be read.
	*/
	bool NotePendingEnds(const IContractInfo& previous, IContractInfo& contract, bool isConcluded) const;
	/// The framework contract and the ones it replaced: the contracts under them still name these
	bool GetFrameworkIds(const IContractInfo& framework, QByteArrayList& frameworkIds) const;
	bool HasContractsUnder(const IContractInfo& framework) const;
	/// A contract whose changed ends wait to be carried into the contracts under it; empty without one
	QByteArray FindFrameworkToPassOn() const;

	/// The way through the contracts under one framework contract
	struct FrameworkPass
	{
		QByteArray frameworkId;
		/// The change of the framework contract that is carried
		QDateTime updatedAt;
		QByteArray cursor;
		/// A contract could not be changed: the framework contract stays noted
		bool isFailed = false;
	};
	struct FrameworkRetry
	{
		QDateTime time;
		int intervalSecs = 0;
	};
	/**
		Carry the changed ends into the next portion of the contracts under the framework contract: a contract that has them
		already is not touched, so the pass may be repeated. Called under the mutex of the changes.
		\return True when the pass is over.
	*/
	bool ChangePortionUnder(FrameworkPass& pass);
	bool ClearPendingEnds(const IContractInfo& framework);
	/// \param frameworkEnds	The new end of the framework contract by the party, invalid where it goes on
	bool ChangeEndsUnderFramework(
				const IContractInfo& contract,
				const QHash<QByteArray, QDateTime>& frameworkEnds,
				const QString& frameworkName,
				QList<QVariantMap>& events);

	/**
		How the initiator knows an organization: false when it does not.
	*/
	bool FindChannel(const QByteArray& initiatorTenantId, const QByteArray& tenantId, const QByteArray& productId, IContractInfo::PartyChannel& channel) const;
	bool HasCommonContract(const QByteArray& tenantId, const QByteArray& otherTenantId, const QByteArray& productId) const;
	bool CheckInvitationLimit(const QByteArray& initiatorTenantId, int unknownCount, QString& errorMessage);
	void RecordInvitations(const QByteArray& initiatorTenantId, int unknownCount);
	/// The name of a role usable by the initiator, empty when it is not
	QString FindRoleName(const QByteArray& roleId, const QByteArray& initiatorTenantId, IPartyRoleInfo::Applicability use) const;
	QString FindTenantName(const QByteArray& tenantId) const;
	QString FindGroupName(const QByteArray& groupId) const;
	/// The name of a party now: an organization or a group
	QString FindPartyName(const IContractInfo& contract, const QByteArray& partyId) const;
	QString CreateNumber(const IContractInfo& contract) const;

	static bool CheckRevision(const IContractInfo& contract, int expectedRevision, QString& errorMessage);
	/**
		Whether the journal of the contract has a record of the kind made by the organization about the subject.
		\return False when the journal could not be read.
	*/
	bool FindJournalEvent(
				const QByteArray& contractId,
				const QByteArray& tenantId,
				IContractEventInfo::EventType eventType,
				const QByteArray& subjectId,
				bool& isFound) const;
	static JournalEntry CreateEntry(const ContractActor& actor, IContractEventInfo::EventType type, const QString& comment = QString());
	static QVariantMap CreateTenantEvent(const QString& type, const IContractInfo& contract, const QByteArray& actorTenantId, const QByteArrayList& recipientTenantIds);

private:
	I_REF(imtbase::IObjectCollection, m_contractCollectionCompPtr);
	I_FACT(IContractInfo, m_contractFactoryCompPtr);
	I_REF(imtbase::IObjectCollection, m_privateCollectionCompPtr);
	I_FACT(IContractPartyPrivateInfo, m_privateFactoryCompPtr);
	I_REF(imtbase::IObjectCollection, m_eventCollectionCompPtr);
	I_FACT(IContractEventInfo, m_eventFactoryCompPtr);
	I_REF(ITenantManager, m_tenantManagerCompPtr);
	I_REF(IPartyRoleCatalog, m_roleCatalogCompPtr);
	I_REF(IContractTypeCatalog, m_typeCatalogCompPtr);
	I_REF(ITenantConnectionRequestManager, m_connectionManagerCompPtr);
	I_REF(ITenantDirectory, m_directoryCompPtr);
	I_REF(ITenantMembershipManager, m_membershipManagerCompPtr);
	I_ATTR(int, m_invitationLimitAttrPtr);
	I_ATTR(int, m_cacheSizeAttrPtr);

	/**
		The groups of the user, if it is an active member of the organization; none otherwise.
		\return False when the membership or the groups could not be read.
	*/
	bool ReadMemberGroupIds(const QByteArray& userId, const QByteArray& tenantId, QByteArrayList& groupIds) const;

	// One change of the contracts at a time: a check and its change must see the same contract
	QMutex m_partnerSetupMutex;
	QMutex m_changeMutex;
	// The pass in the background and the framework contracts it failed for
	FrameworkPass m_frameworkPass;
	QHash<QByteArray, FrameworkRetry> m_frameworkRetries;

	// What was read or written, given out as copies. Bounded by CacheSize: the least recently used goes first
	static constexpr qsizetype s_partyContractIdsPerCacheEntry = 100;
	// The users of the groups who did not answer, read in portions of this many
	static constexpr int s_offeredMemberPortionSize = 1000;
	// The answers of the given users, read in portions of this many
	static constexpr int s_acceptancePortionSize = 500;
	// The contracts of a listing, read in portions of this many
	static constexpr int s_contractPortionSize = 200;
	mutable QMutex m_cacheMutex;
	mutable QCache<QByteArray, IContractInfoSharedPtr> m_contractCache;
	// The contracts of an organization, as many as their IDs cost
	mutable QCache<QByteArray, QByteArrayList> m_partyContractIdsCache;
	mutable QCache<QByteArray, IContractPartyPrivateInfoSharedPtr> m_privateInfoCache;
	// The answers of the users by contract and user; a null one is no answer
	mutable QCache<QByteArray, IContractMemberAcceptanceSharedPtr> m_acceptanceCache;
	// The contracts giving permissions to a set of grantees, as of the generation of the contracts they were read in: a
	// change of any contract makes them old, an answer of a user or a record of a party does not. Bounded: it is read on
	// every check of the permissions of a user
	struct GrantContractIds
	{
		quint64 generation = 0;
		QByteArrayList contractIds;
	};
	static constexpr int s_maxGrantCacheEntries = 10000;
	mutable QCache<QByteArray, GrantContractIds> m_grantContractIdsCache{s_maxGrantCacheEntries};
	// Advanced by every change: a read that started before one does not put its older copy into the caches
	mutable quint64 m_cacheGeneration = 0;
	// Advanced only by a stored or removed contract: what the contracts give does not change with anything else
	mutable quint64 m_contractGeneration = 0;

	// The invitations of unknown organizations of an initiator in the last hour
	QHash<QByteArray, QList<QDateTime>> m_unknownInvitations;
};


} // namespace imtauth


