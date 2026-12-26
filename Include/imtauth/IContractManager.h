// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QMutex>
#include <QtCore/QUuid>

// ACF includes
#include <istd/TNullableValue.h>

// ImtCore includes
#include <imtauth/IContractAudience.h>
#include <imtauth/IContractDocumentJournal.h>
#include <imtauth/IContractProvider.h>


namespace imtauth
{


/**
	Who acts on a contract: a user on behalf of an organization.
*/
struct ContractActor
{
	QByteArray tenantId;
	QByteArray userId;
	QString userName;
	QByteArray productId;
};


struct ContractSignatureRequest
{
	QString position;
};


struct ContractPrivateInfoUpdate
{
	istd::TNullableValue<QString> internalNumber;
	istd::TNullableValue<QByteArray> responsibleUserId;
	istd::TNullableValue<QString> notes;
	istd::TNullableValue<int> reminderDays;
};


/**
	A party of a contract that receives the permissions of the organization of the actor.
*/
struct ContractAllocationTarget
{
	QByteArray contractId;
	QByteArray granteeTenantId;
};

typedef QList<ContractAllocationTarget> ContractAllocationTargets;


/**
	What became of the permissions of one target, or of one allocation following a template.
*/
struct ContractAllocationResult
{
	enum Status
	{
		/// Given, or changed to follow the template
		RS_DONE = 0,
		/// Already as wanted: given by the same template before, or the template did not change it
		RS_UNCHANGED,
		RS_FAILED
	};

	QByteArray contractId;
	QByteArray granteeTenantId;
	QByteArray allocationId;
	Status status = RS_FAILED;
	QString errorMessage;
};

typedef QList<ContractAllocationResult> ContractAllocationResults;


/**
	A role of the organization of the actor the template of a role of the parties may give: what of it a party receives
	in a contract of the product, and what of it stays out because the organization may not give it there.
*/
struct ContractGrantableRole
{
	QByteArray roleId;
	QString name;
	QString description;
	/// Its permissions, the ones of its included roles too, that a party receives
	QByteArrayList permissionIds;
	/// Its permissions out of the product or of the permissions of the organization
	QByteArrayList excludedPermissionIds;
};

typedef QList<ContractGrantableRole> ContractGrantableRoles;


/**
	The one setup contract of a partner. Regular drafts have random IDs. The stable UUID also keeps two writers
	from creating separate agreements for the same setup, even across a restart.
*/
inline QByteArray GetPartnerSetupContractId(const QByteArray& partnerTenantId)
{
	return QUuid::createUuidV5(QUuid(partnerTenantId), QByteArrayLiteral("ImtCore/CreatePartnerTenant")).toByteArray(QUuid::WithoutBraces);
}


/**
	The life of the contracts: the draft of the initiator, the review and the signatures of the parties,
	the leaving of a party and the end of a contract.
	A change of the terms takes the expected revision; a change made meanwhile refuses it.
	The access rights of the actor are checked by the caller, the rules of the contract here.
	\ingroup Tenant
*/
class IContractManager: virtual public IContractProvider
{
public:
	/**
		Create a draft of the organization of the actor, a party of it.
		The new parties must be known to the initiator: in its address book, parties of a common contract or listed in the directory.
		\return The id of the contract, empty when refused.
	*/
	virtual QByteArray CreateContract(const ContractActor& actor, const IContractInfo& draft, QString& errorMessage) = 0;

	/// Serializes a setup and its retries across the request handlers sharing this manager.
	virtual QMutex& GetPartnerSetupMutex() = 0;

	/// Store the two signatures and the agreement together. Only for a new organization set up by the actor's organization.
	virtual QByteArray ConcludePartnerContract(
				const ContractActor& actor,
				const IContractInfo& draft,
				const QByteArray& partnerTenantId,
				const ContractSignatureRequest& partnerSignature,
				QString& errorMessage) = 0;

	/**
		Change the terms. After the contract was sent every approval and signature ends with the change.
	*/
	virtual bool UpdateContract(const ContractActor& actor, const IContractInfo& draft, int expectedRevision, QString& errorMessage) = 0;

	/**
		Add the organization of a connection code as a party.
	*/
	virtual bool AddPartyByCode(
				const ContractActor& actor,
				const QByteArray& contractId,
				int expectedRevision,
				const QString& connectionCode,
				const QByteArray& roleId,
				QString& errorMessage) = 0;

	/**
		Remove a draft that was never sent.
	*/
	virtual bool RemoveContract(const ContractActor& actor, const QByteArray& contractId, QString& errorMessage) = 0;

	virtual bool SubmitContract(const ContractActor& actor, const QByteArray& contractId, int expectedRevision, QString& errorMessage) = 0;
	virtual bool CancelContract(const ContractActor& actor, const QByteArray& contractId, const QString& reason, QString& errorMessage) = 0;
	virtual bool RequestChanges(const ContractActor& actor, const QByteArray& contractId, int expectedRevision, const QString& comment, QString& errorMessage) = 0;
	virtual bool ApproveContract(const ContractActor& actor, const QByteArray& contractId, int expectedRevision, QString& errorMessage) = 0;
	/**
		Sign the terms on behalf of the organization of the actor. A party linked with it whose role towards it
		is a role of the organization with a template given by itself (IPartyRoleInfo::IsTemplateAutoGiven)
		receives the template of the role with the signature.
	*/
	virtual bool SignContract(
				const ContractActor& actor,
				const QByteArray& contractId,
				int expectedRevision,
				const ContractSignatureRequest& signature,
				QString& errorMessage) = 0;
	virtual bool DeclineContract(const ContractActor& actor, const QByteArray& contractId, const QString& comment, QString& errorMessage) = 0;
	/**
		The user of the actor, in a group party of an internal contract signed by the organization, accepts its terms
		or declines them for itself. A later answer replaces an earlier one; a decline gives a reason.
	*/
	virtual bool AnswerContract(
				const ContractActor& actor,
				const QByteArray& contractId,
				int expectedRevision,
				bool isAccepted,
				const QString& comment,
				QString& errorMessage) = 0;
	/**
		Remind the users of the groups who did not answer an internal contract of the organization of the actor.
	*/
	virtual bool RemindContractMembers(const ContractActor& actor, const QByteArray& contractId, QString& errorMessage) = 0;

	/**
		Put users into the list of a contract with people of the organization of the actor: its members and the users it
		created only. The list is no part of the terms: the revision and the signatures stay. A contract in force offers
		its terms to the users added who must accept it.
		\param request The contract, the source and the users; the organization and the user who adds are the actor's.
	*/
	virtual bool AddContractAudience(const ContractActor& actor, const ContractAudienceAddRequest& request, ContractAudienceChange& change, QString& errorMessage) = 0;

	/**
		Take users out of the list of a contract of the organization of the actor: the contract gives them nothing more.
		\param change The users taken out, also when the command failed after a part of them.
	*/
	virtual bool RemoveContractAudience(
				const ContractActor& actor,
				const QByteArray& contractId,
				const QByteArrayList& userIds,
				ContractAudienceChange& change,
				QString& errorMessage) = 0;

	/**
		Offer the terms of the internal contracts in force to the user, who became bound by them through the groups and
		did not answer; a user asked already is not asked again.
		\return False when the contracts or the memberships of the user could not be read completely.
	*/
	virtual bool OfferTermsToMember(const QByteArray& userId) = 0;

	/**
		Offer the terms of the internal contracts in force binding the group or a group including it to the users who
		became bound by them and did not answer, e.g. after the group was put into another one.
	*/
	virtual bool OfferTermsOfGroup(const QByteArray& groupId) = 0;

	/**
		Tell that users may be bound by other contracts than before, so the offers of the contracts are checked again.
		\param tenantId	The organization whose contracts are checked; empty for all.
		\param userIds	The users that changed, when no others did: only the contracts that can concern them are checked,
						\sa IContractProvider::GetOfferingContractIds. Empty for any users.
	*/
	virtual void NotifyContractAudienceChanged(const QByteArray& tenantId = QByteArray(), const QByteArrayList& userIds = QByteArrayList()) = 0;

	/**
		The party leaves the contract after the notice period, or at once when it gives the breach as the reason.
	*/
	virtual bool GiveNotice(const ContractActor& actor, const QByteArray& contractId, const QString& reason, bool isImmediate, QString& errorMessage) = 0;
	virtual bool RevokeNotice(const ContractActor& actor, const QByteArray& contractId, QString& errorMessage) = 0;
	virtual bool GiveNonRenewalNotice(const ContractActor& actor, const QByteArray& contractId, QString& errorMessage) = 0;

	/**
		The organization of the actor gives its own permissions to a party it is linked with; it decides it alone,
		so the terms and the signatures stay. The permissions work while the contract is in force.
		The grantor and the link of \c allocation are set here.
		An allocation naming a template role of the grantor takes the permissions of the template, not the ones given;
		the same template is given to the same party of a contract once.
	*/
	virtual bool GiveAllocation(const ContractActor& actor, const QByteArray& contractId, const IContractInfo::Allocation& allocation, QString& errorMessage) = 0;

	/**
		Give the same permissions to the parties of many contracts at once, e.g. the template of a role to every subscriber.
		Each target is given alone: one refused target does not stop the others, its result tells why.
		A target given the same template before is left unchanged.
		\return False when nothing was tried, e.g. the template is not one of the organization of the actor.
	*/
	virtual bool GiveAllocations(
				const ContractActor& actor,
				const IContractInfo::Allocation& allocation,
				const ContractAllocationTargets& targets,
				ContractAllocationResults& results,
				QString& errorMessage) = 0;

	/**
		The template of a role of the organization of the actor changed: every allocation it gave by the template
		in the contracts of the product of the actor takes the permissions of the template now.
		A template of another product gives nothing in the product of the actor: its allocations there are emptied.
		The allocations of ended contracts stay as they were.
		\return False when nothing was tried, e.g. the role is not one of the organization of the actor.
	*/
	virtual bool ApplyRoleTemplate(const ContractActor& actor, const QByteArray& roleId, ContractAllocationResults& results, QString& errorMessage) = 0;

	/**
		The roles of the organization of the actor in its product a role of the parties may give to the parties in it,
		sorted by the name.
		\param roleIdsPtr [optional] Only these roles; the others are not read. All of them when null.
	*/
	virtual bool GetGrantableRoles(
				const ContractActor& actor,
				ContractGrantableRoles& roles,
				QString& errorMessage,
				const QByteArrayList* roleIdsPtr = nullptr) const = 0;

	/**
		The permissions the organization of the actor may give to the parties of its contracts: of its product and held by it.
		A framework contract may bound them further for its parties.
	*/
	virtual bool GetGrantablePermissions(const ContractActor& actor, QByteArrayList& permissionIds, QString& errorMessage) const = 0;

	/**
		The organization of the actor takes back permissions it gave.
	*/
	virtual bool WithdrawAllocation(const ContractActor& actor, const QByteArray& contractId, const QByteArray& allocationId, QString& errorMessage) = 0;

	/**
		Record an attachment the caller stored. An internal one is seen by the party of the actor only.
		A file attached before the contract is concluded is a part of the terms.
	*/
	virtual bool AddAttachment(
				const ContractActor& actor,
				const QByteArray& contractId,
				const IContractInfo::Attachment& attachment,
				bool isInternal,
				QString& errorMessage) = 0;

	/**
		Change the supplied fields of the records the party keeps for itself.
	*/
	virtual bool SetPrivateInfo(const ContractActor& actor, const QByteArray& contractId, const ContractPrivateInfoUpdate& update, QString& errorMessage) = 0;

	/**
		Decide who of the party of the actor sees the documents shared with it under the contract,
		unless it decided it for a share itself: a value of IDocumentShareInfo::DistributionMode except DDM_CONTRACT_DEFAULT,
		or -1 to leave it to the product. Giving them to no group is giving them to the distributors only.
	*/
	virtual bool SetDocumentDistribution(
				const ContractActor& actor,
				const QByteArray& contractId,
				int distributionMode,
				const QByteArrayList& groupIds,
				QString& errorMessage) = 0;
	/**
		Give the permissions an allocation gives the party of the actor to its groups; no group is nobody.
	*/
	virtual bool SetAllocationGroups(
				const ContractActor& actor,
				const QByteArray& contractId,
				const QByteArray& allocationId,
				const QByteArrayList& groupIds,
				QString& errorMessage) = 0;
	/**
		Choose the groups of the organization of the actor getting what the other parties give it: for one allocation,
		for all allocations of a contract (no allocation ID), or for all contracts of the product of the actor (no contract ID).
		No group is nobody. \c isInherited drops the choice, so the level above decides; with nothing above, nobody gets it.
	*/
	virtual bool SetReceivedGroups(
				const ContractActor& actor,
				const QByteArray& contractId,
				const QByteArray& allocationId,
				bool isInherited,
				const QByteArrayList& groupIds,
				QString& errorMessage) = 0;

	/**
		Record what a product server did to the documents shared under the contracts of the product:
		the journal of a contract shows an event to its two parties only, and the other party is told.
		Every event is checked before any is recorded: the contract belongs to the product and both organizations are its parties.
		An event whose ID was recorded before is skipped, so the product server may send the events again after a failure.
		\param isRetryablePtr Receives true when the events were valid but not all could be stored: sending them again records the rest.
	*/
	virtual bool RecordDocumentEvents(const QByteArray& productId, const ContractDocumentEvents& events, QString& errorMessage, bool* isRetryablePtr = nullptr) = 0;
	/**
		Note a reminder sent to the party.
		\return False when it was noted before, or could not be noted.
	*/
	virtual bool RecordReminder(const QByteArray& contractId, const QByteArray& tenantId, const QByteArray& reminderKey) = 0;

	/**
		Tell the parties of the contracts that changed by the time alone: after \c from and not later than \c to a contract
		started or ended, or permissions given in it started or ended. Nobody saves a contract at these times.
		\return False when the contracts could not be selected: the same times are announced again then.
	*/
	virtual bool AnnounceTimeChanges(const QDateTime& from, const QDateTime& to) = 0;

	/**
		Carry the changed end of a framework contract into the next portion of the contracts under it. One that could not be
		changed is tried again some minutes later.
		\return False when nothing waits: to be asked again later.
	*/
	virtual bool ChangeNextContractsUnderFrameworks() = 0;
};


} // namespace imtauth


