// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QSet>

// ImtCore includes
#include <imtauth/IContractInfo.h>
#include <imtauth/IContractPartyPrivateInfo.h>
#include <imtauth/ITenantRelationshipProvider.h>


namespace imtauth
{


class IContractProvider;


/**
	State of a whole contract, computed from the facts of the contract and of its parties.
*/
enum ContractState
{
	CS_DRAFT = 0,
	CS_NEGOTIATION,
	CS_SIGNING,
	CS_REJECTED,
	CS_CANCELLED,
	/// Signed by all parties, comes into force later
	CS_SIGNED,
	CS_ACTIVE,
	CS_EXPIRED,
	CS_TERMINATED,
	CS_SUPERSEDED
};


enum ContractStateFlag
{
	CSF_NONE = 0,
	CSF_CHANGES_REQUESTED = 1,
	/// The contract ends at endsAt: it is terminated, or a party leaves and the others no longer hold it
	CSF_TERMINATING = 2,
	/// The current period ends soon
	CSF_EXPIRING = 4,
	/// A party stopped its allocations
};


/**
	The state computed at a time; a result, not stored.
*/
struct ContractStateInfo
{
	ContractState state = CS_DRAFT;
	int flags = CSF_NONE;
	/// Start of the effect, invalid before all parties signed
	QDateTime effectiveStart;
	/// End of the current period, invalid for a contract without an end
	QDateTime periodEnd;
	/// When the contract ends, for CSF_TERMINATING
	QDateTime endsAt;
	/// When a contract that is over ended
	QDateTime endedAt;
};


int FindContractParty(const IContractInfo::Parties& parties, const QByteArray& tenantId);
int FindContractLink(const IContractInfo::Links& links, const QByteArray& linkId);
int FindContractLinkOfPair(const IContractInfo::Links& links, const QByteArray& tenantId, const QByteArray& otherTenantId);
/**
	The roles the other side of a link has towards an organization of the link: its role in the link, then its role
	in the contract. The template of a role is given to a party in that role only.
*/
QByteArrayList GetLinkedPartyRoleIds(const IContractInfo::Parties& parties, const IContractInfo::Link& link, const QByteArray& tenantId);
int FindContractAllocation(const IContractInfo::Allocations& allocations, const QByteArray& allocationId);
/**
	The allocation the grantor gave the grantee by the template of its role, -1 when there is none.
*/
int FindTemplateAllocation(const IContractInfo::Allocations& allocations, const QByteArray& grantorTenantId, const QByteArray& granteeTenantId, const QByteArray& templateRoleId);
int FindContractAttachment(const IContractInfo::Attachments& attachments, const QByteArray& attachmentId);
/**
	The organizations of the parties, without the groups of an internal contract.
*/
QByteArrayList GetContractPartyTenantIds(const IContractInfo& contract);

/**
	The groups of the parties of an internal contract.
*/
QByteArrayList GetContractPartyGroupIds(const IContractInfo& contract);

/**
	An internal contract: the initiator and groups of it.
*/
bool IsInternalContract(const IContractInfo& contract);

/**
	What a user of a group party answered to an internal contract.
*/
enum ContractMemberAnswer
{
	CMA_PENDING = 0,
	CMA_ACCEPTED,
	CMA_DECLINED
};

/**
	A contract an internal contract supersedes, with the answer of the user to it.
*/
struct SupersededMemberContract
{
	const IContractInfo* contractPtr = nullptr;
	ContractMemberAnswer answer = CMA_PENDING;
};

typedef QList<SupersededMemberContract> SupersededMemberContracts;

/**
	The permissions an internal contract gives now a user who is in the groups, sorted.
	A user who did not answer a contract that needs the personal acceptance keeps, for its transition period,
	what both the contract and a superseded contract the user held give.
	\param userGroupIds The groups of the user with their parent groups.
*/
QByteArrayList GetMemberPermissions(
			const IContractInfo& contract,
			const QSet<QByteArray>& userGroupIds,
			ContractMemberAnswer answer,
			const SupersededMemberContracts& superseded,
			const QDateTime& now);

/**
	The user did not answer the contract yet and keeps, for its transition period, a superseded contract the user held.
*/
bool IsMemberInTransition(
			const IContractInfo& contract,
			ContractMemberAnswer answer,
			const SupersededMemberContracts& superseded,
			const QDateTime& now);

/**
	What the user answered to an internal contract.
	\return False when the answer could not be read.
*/
bool ReadMemberAnswer(const IContractProvider& provider, const QByteArray& contractId, const QByteArray& userId, ContractMemberAnswer& answer);

/**
	The contracts the contract supersedes.
	\return False when one of them could not be read.
*/
bool ReadSupersededContracts(const IContractProvider& provider, const IContractInfo& contract, ContractInfoList& contracts);

/**
	The superseded contracts with the answers of the user to them; the items point into \c contracts.
	\return False when an answer could not be read.
*/
bool ReadSupersededMemberAnswers(
			const IContractProvider& provider,
			const ContractInfoList& contracts,
			const QByteArray& userId,
			SupersededMemberContracts& superseded);

/**
	A file attached before the contract was concluded: a part of the terms the parties sign.
*/
bool IsTermsAttachment(const IContractInfo& contract, const IContractInfo::Attachment& attachment);

/**
	The groups a party chose for one allocation; false when it chose none for it, so the allocation follows the contract.
*/
bool FindAllocationGroupIds(const IContractPartyPrivateInfo& privateInfo, const QByteArray& allocationId, QByteArrayList& groupIds);
/**
	Choose the groups of one allocation; an empty choice is nobody.
*/
void SetAllocationGroupIds(IContractPartyPrivateInfo& privateInfo, const QByteArray& allocationId, const QByteArrayList& groupIds);
/**
	The allocation follows the received groups of the contract again.
*/
void RemoveAllocationGroupIds(IContractPartyPrivateInfo& privateInfo, const QByteArray& allocationId);

/**
	The record of an organization for all its contracts of a product, kept with the records of the contracts:
	its contract ID is no ID of a contract.
*/
QByteArray GetOrganizationRecordId(const QByteArray& productId);

/**
	The groups of the party getting the permissions of an allocation: the ones of the allocation, else of the contract,
	else of the organization; none is nobody.
	\param organizationRecordPtr [optional] The record of the organization; none chose no groups.
*/
QByteArrayList GetReceivedGroupIds(
			const IContractPartyPrivateInfo& privateInfo,
			const IContractPartyPrivateInfo* organizationRecordPtr,
			const QByteArray& allocationId);

/**
	A contract comes into force at its effectiveFrom, otherwise when the last party signed.
*/
QDateTime GetContractEffectiveStart(const IContractInfo& contract);

/**
	End of the period running at \c now: the first end, extended by the renewals the notices of non-renewal allow.
	Invalid for a contract without an end.
*/
QDateTime GetContractPeriodEnd(const IContractInfo& contract, const QDateTime& now);

/**
	A party is bound by the contract at \c time: it signed and had not left yet.
*/
bool IsPartyBoundAt(const IContractInfo& contract, const IContractInfo::Party& party, const QDateTime& time);

ContractStateInfo ComputeContractState(const IContractInfo& contract, const QDateTime& now);

/**
	The contract is in force: only then its links, allocations and exchanges work.
*/
bool IsContractInForce(const IContractInfo& contract, const QDateTime& now);

bool IsLinkInForce(const IContractInfo& contract, const IContractInfo::Link& link, const QDateTime& now);

bool IsAllocationInForce(const IContractInfo& contract, const IContractInfo::Allocation& allocation, const QDateTime& now);

/**
	A party gives and takes back its permissions until the contract ends, unless it declined or left it.
*/
bool CanPartyGiveAllocations(const IContractInfo& contract, const QByteArray& tenantId, const QDateTime& now);

/**
	The time a link of a contract signed by all parties began and, when it is over, ended.
	\return False when the contract binds nobody: not signed by all parties.
*/
bool GetLinkPeriod(const IContractInfo& contract, const IContractInfo::Link& link, const QDateTime& now, RelationshipPeriod& period);

/**
	SHA-256 of what the parties sign: the terms, the parties, the links, the references
	and the content of the files of the terms. The permissions a party gives are its own decision, not a term.
*/
QByteArray ComputeContractContentHash(const IContractInfo& contract);


} // namespace imtauth


