// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

#include <QtCore/QSet>


// ACF includes
#include <istd/IChangeable.h>

// ImtCore includes
#include <imtauth/IContractInfo.h>
#include <imtauth/IContractPartyPrivateInfo.h>
#include <imtauth/IContractEventInfo.h>
#include <imtauth/IContractJournal.h>
#include <imtauth/IContractMemberAcceptance.h>
#include <imtauth/IUserContractProvider.h>


namespace imtauth
{


/**
	A user of the groups of an internal contract.
*/
struct ContractMember
{
	QByteArray userId;
	QString userName;
	/// The groups of the contract the user is in, also through a nested group
	QByteArrayList groupIds;
};

typedef QList<ContractMember> ContractMembers;


/**
	A page of the users of the groups of an internal contract with their answers, by name.
*/
struct ContractMemberListRequest
{
	QByteArray contractId;
	/// Part of the name of the user
	QString text;
	/// -1 for every answer, else a ContractMemberAnswer
	int answer = -1;
	int offset = 0;
	/// Negative: to the end
	int count = 50;
};


/**
	A user of the groups of an internal contract with its answer.
*/
struct ContractMemberRow
{
	ContractMember member;
	/// A ContractMemberAnswer
	int answer = 0;
	QDateTime answeredAt;
	/// The reason the user gave with the answer
	QString comment;
};


struct ContractMemberPage
{
	QList<ContractMemberRow> rows;
	/// The users the request selects, of every page
	int totalCount = 0;
	/// The users of the groups, whatever the request selects
	int memberCount = 0;
	int acceptedCount = 0;
	int declinedCount = 0;
};


/**
	A page of the contracts a list shows, most recently changed first.
*/
struct ContractListRequest
{
	QByteArray tenantId;
	/// Empty: the contracts of every product
	QByteArray productId;
	/// The contracts of the organization: its manager sees them
	bool includeOrganization = false;
	/// The concluded internal contracts of the organization binding a group of this user, if it is an active member
	QByteArray memberUserId;
	/// Part of the number or of the name
	QString text;
	/// Without the drafts never sent
	bool sentOnly = false;
	/// Without this contract
	QByteArray excludedContractId;
	/// Only the contracts with this party
	QByteArray counterpartyId;
	int offset = 0;
	/// Negative: to the end
	int count = -1;
};


/**
	A page of a list of contracts.
*/
struct ContractListPage
{
	ContractInfoList contracts;
	/// The number of all contracts the request selects
	int totalCount = 0;
	/// The contracts of the page that bind a group of the member user of the request now
	QSet<QByteArray> memberContractIds;
};


/**
	Read access to the contracts of the organizations; every result is a copy of its own.
	\ingroup Tenant
*/
class IContractProvider: virtual public istd::IChangeable
{
public:
	/**
		\return Null when there is no such contract or it could not be read.
	*/
	virtual IContractInfoUniquePtr GetContract(const QByteArray& contractId) const = 0;

	/**
		The contracts the organization is a party of; a draft only for its initiator.
		\param isReadPtr [optional] False when the contracts could not be read completely.
	*/
	virtual ContractInfoList GetContractsOfParty(const QByteArray& tenantId, const QByteArray& productId, bool* isReadPtr = nullptr) const = 0;

	/**
		The contracts of the organization that did not end: the ones it can still give permissions by. Selected in the
		database by the party, the product and the state, without the ended contracts of the years before; a draft only
		for its initiator.
		\param isReadPtr [optional] False when the contracts could not be read completely.
	*/
	virtual ContractInfoList GetUnendedContractsOfParty(const QByteArray& tenantId, const QByteArray& productId, bool* isReadPtr = nullptr) const = 0;

	/**
		The concluded contracts of the organization with a list of users: found by the index of the parties, without
		reading the other contracts of the organization.
		\param isReadPtr [optional] False when the contracts could not be read completely.
	*/
	virtual ContractInfoList GetAudienceContracts(const QByteArray& tenantId, const QByteArray& productId, bool* isReadPtr = nullptr) const = 0;

	/**
		The sent contracts with a link of the two organizations.
		\param isReadPtr [optional] False when the contracts could not be read completely.
	*/
	virtual ContractInfoList GetContractsOfPair(const QByteArray& tenantId, const QByteArray& otherTenantId, const QByteArray& productId, bool* isReadPtr = nullptr) const = 0;

	/**
		The contracts that did not end: negotiated, signed or in force.
		\param isReadPtr [optional] False when the contracts could not be read completely.
	*/
	virtual ContractInfoList GetOpenContracts(bool* isReadPtr = nullptr) const = 0;

	/**
		A portion of the contracts in force whose end or renewal can come within the days: the ones that end in them and the
		renewing ones. Selected in the database by their IDs, after the cursor: every renewing contract is one of them.
		\param cursor	[in, out] The ID the portion follows, empty for the first; set to the last ID of the portion, and
						empty when no portion follows.
		\param count		The most contracts of a portion.
		\param isReadPtr [optional] False when the contracts could not be read completely.
	*/
	virtual ContractInfoList GetContractsEndingWithin(int days, QByteArray& cursor, int count, bool* isReadPtr = nullptr) const = 0;

	/**
		The internal contracts signed or in force that offer their terms to users: they need the personal acceptance or
		have a list of users. Selected in the database, without reading the other contracts.
		\param initiatorTenantIds	The organizations that made them; empty for all.
		\param partyIds				One of the parties, e.g. groups; empty for all.
		\param isReadPtr [optional] False when the contracts could not be read completely.
	*/
	virtual ContractInfoList GetOfferingContracts(
				const QByteArrayList& initiatorTenantIds,
				const QByteArrayList& partyIds,
				bool* isReadPtr = nullptr) const = 0;

	/**
		The IDs of the contracts GetOfferingContracts would read, by their stored state, without reading them: a
		caller goes through tens of thousands of them a portion at a time.
		\param initiatorTenantIds	The organizations that made them; empty for all.
		\param isReadPtr [optional] False when the IDs could not be read completely.
	*/
	virtual QByteArrayList GetOfferingContractIds(const QByteArrayList& initiatorTenantIds, bool* isReadPtr = nullptr) const = 0;

	/**
		The sent contracts of the product that give permissions to one of the grantees (organizations or groups), from
		the grantor if it is given. Selected by the index of the permissions, without reading the other contracts of the
		parties, so the cost follows the contracts of the grantees and not the size of their organizations.
		\param isReadPtr [optional] False when the contracts could not be read completely.
	*/
	virtual ContractInfoList GetContractsGivingTo(
				const QByteArrayList& granteeTenantIds,
				const QByteArray& grantorTenantId,
				const QByteArray& productId,
				bool* isReadPtr = nullptr) const = 0;
	/**
		A page of the contracts the list of the organization shows, selected, counted and cut in the database.
		\return False when the contracts could not be read completely.
	*/
	virtual bool ListContracts(const ContractListRequest& request, ContractListPage& page) const = 0;

	/**
		A page of the contracts of a user from every organization (IUserContractProvider); the groups of the request are
		the ones of the user with their parent groups, whatever it gives.
		\return False when the contracts could not be read, or when the contracts of the users cannot be listed.
	*/
	virtual bool ListUserContracts(const UserContractListRequest& request, UserContractPage& page) const = 0;

	/**
		The IDs of the ended contracts that asked their users for the acceptance: their offers are withdrawn. None of
		the contracts is read.
	*/
	virtual QByteArrayList GetEndedGroupContractIds(bool* isReadPtr = nullptr) const = 0;

	/**
		What the party keeps for itself; an empty record for a party that kept nothing.
		\return Null when the record could not be read.
	*/
	virtual IContractPartyPrivateInfoUniquePtr GetPrivateInfo(const QByteArray& contractId, const QByteArray& tenantId) const = 0;

	/**
		A page of the journal of the contract as the party sees it: the common entries and its own private ones, the newest first.
		A journal grows with every answer of a user, so it is read a page at a time.
	*/
	virtual bool ListEvents(const ContractEventListRequest& request, ContractEventPage& page) const = 0;
	/**
		The answer of a user to an internal contract; null when the user did not answer.
		\param isReadPtr [optional] False when the answer could not be read.
	*/
	virtual IContractMemberAcceptanceUniquePtr GetMemberAcceptance(const QByteArray& contractId, const QByteArray& userId, bool* isReadPtr = nullptr) const = 0;
	/**
		The answers of the given users to an internal contract; a user who did not answer has none. Only these answers are
		read: a contract may have tens of thousands of them.
		\param isReadPtr [optional] False when the answers could not be read completely.
	*/
	virtual ContractMemberAcceptanceList GetMemberAcceptances(const QByteArray& contractId, const QByteArrayList& userIds, bool* isReadPtr = nullptr) const = 0;
	/**
		The active members of the organization in the groups of an internal contract that are bound by it, sorted by the name.
		\return False when they could not be read completely.
	*/
	virtual bool GetContractMembers(const QByteArray& contractId, ContractMembers& members) const = 0;
	/**
		A page of the users of GetContractMembers() with their answers and the counts of all of them, selected and cut in
		the database when it can.
		\return False when they could not be read.
	*/
	virtual bool ListContractMembers(const ContractMemberListRequest& request, ContractMemberPage& page) const = 0;
	/**
		The users of \a userIds who are users of GetContractMembers(), in no order: only these are looked up.
		\return False when they could not be read.
	*/
	virtual bool FilterContractMembers(const QByteArray& contractId, const QByteArrayList& userIds, QByteArrayList& memberIds) const = 0;
	/**
		The internal contracts of the organization the user is in a bound group of, concluded and not ended.
		\param isReadPtr [optional] False when the contracts could not be read completely.
	*/
	virtual ContractInfoList GetMemberContracts(const QByteArray& userId, const QByteArray& tenantId, const QByteArray& productId, bool* isReadPtr = nullptr) const = 0;
};


} // namespace imtauth


