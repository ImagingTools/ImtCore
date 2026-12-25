// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QHash>
#include <QtCore/QList>
#include <QtCore/QStringList>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtauth
{


/**
	A user a contract with people addresses: an entry of the list of its party of the kind PK_AUDIENCE.
*/
struct ContractAudienceEntry
{
	/// How the user came into the list
	enum Source
	{
		S_MANUAL = 0,
		S_IMPORT,
		/// All the users the organization created
		S_CREATED_USERS,
		S_FILTER,
		/// The user asked for the contract
		S_USER_REQUEST
	};

	/// What the user answered to the contract
	enum Answer
	{
		A_PENDING = 0,
		A_ACCEPTED,
		A_DECLINED
	};

	QByteArray userId;
	QString userName;
	Source source = S_MANUAL;
	QDateTime addedAt;
	QByteArray addedByUserId;
	/// The user must accept the contract: -1 as the contract requires it, 0 no, 1 yes
	int acceptanceRequired = -1;
	Answer answer = A_PENDING;
	QDateTime answeredAt;
	/// The reason the user gave with the answer
	QString comment;
};

typedef QList<ContractAudienceEntry> ContractAudienceEntries;


/**
	A page of the list of the users a contract addresses, by name.
*/
struct ContractAudienceListRequest
{
	QByteArray contractId;
	/// Part of the name of the user
	QString text;
	/// -1 for every answer, else a ContractAudienceEntry::Answer
	int answer = -1;
	int offset = 0;
	/// Negative: to the end
	int count = 50;
};


struct ContractAudiencePage
{
	ContractAudienceEntries entries;
	/// The users the request selects, of every page
	int totalCount = 0;
	/// The users the contract addresses, the ones who accepted and the ones who declined
	int audienceCount = 0;
	int acceptedCount = 0;
	int declinedCount = 0;
};


/**
	A page of the users an organization can add to the list of a contract: its members and the users connected to it
	(created by it, or connected by an invitation or a code), without the ones the list has.
*/
struct ContractAudienceCandidateRequest
{
	QByteArray tenantId;
	QByteArray contractId;
	/// Part of the name of the user
	QString text;
	int offset = 0;
	int count = 20;
};


struct ContractAudienceCandidate
{
	QByteArray userId;
	QString userName;
	/// A member of the organization, else a user connected to it
	bool isMember = false;
};


struct ContractAudienceCandidatePage
{
	QList<ContractAudienceCandidate> candidates;
	int totalCount = 0;
};


/**
	Users to put into the list of a contract. Only the active members of the organization and the users connected to it
	are added: no other user is visible to it.
*/
struct ContractAudienceAddRequest
{
	QByteArray contractId;
	/// The initiator of the contract
	QByteArray tenantId;
	QByteArray addedByUserId;
	ContractAudienceEntry::Source source = ContractAudienceEntry::S_MANUAL;
	/// -1 as the contract requires it, 0 no, 1 yes
	int acceptanceRequired = -1;
	/// The users, for every source but S_IMPORT and S_CREATED_USERS
	QByteArrayList userIds;
	/// Logins or e-mail addresses of the users, for S_IMPORT
	QStringList identifiers;
};


/**
	What became of a change of the list.
*/
struct ContractAudienceChange
{
	int addedCount = 0;
	/// Users the list had already
	int alreadyCount = 0;
	int removedCount = 0;
	/// The users and identifiers that are no user the organization can add
	QStringList notFound;
	/// The users added or removed, at most IContractAudience::s_maxListedUsers; isTruncated when there were more
	QByteArrayList userIds;
	bool isTruncated = false;
};


/**
	A contract that addresses a user.
*/
struct UserAudienceEntry
{
	QByteArray contractId;
	/// -1 as the contract requires it, 0 no, 1 yes
	int acceptanceRequired = -1;
};

typedef QList<UserAudienceEntry> UserAudienceEntries;


/**
	The users the contracts with people address. The lists are stored apart from the contracts, a list can have tens of
	thousands of users: everything is read a page at a time, and the contracts of a user are found by the index of its ID.
	A removed user stays in the list as removed, for the history.
	\ingroup Tenant
*/
class IContractAudience: virtual public istd::IPolymorphic
{
public:
	static constexpr int s_maxListedUsers = 500;

	virtual bool AddUsers(const ContractAudienceAddRequest& request, ContractAudienceChange& change) = 0;
	virtual bool RemoveUsers(const QByteArray& contractId, const QByteArrayList& userIds, ContractAudienceChange& change) = 0;

	/**
		Forgets the list of a contract that is removed: every user of it, the history and the revision.
	*/
	virtual bool RemoveAudience(const QByteArray& contractId) = 0;
	virtual bool ListAudience(const ContractAudienceListRequest& request, ContractAudiencePage& page) const = 0;
	virtual bool ListCandidates(const ContractAudienceCandidateRequest& request, ContractAudienceCandidatePage& page) const = 0;

	/**
		The contracts addressing the user now.
	*/
	virtual bool GetUserAudiences(const QByteArray& userId, UserAudienceEntries& entries) const = 0;

	/**
		The entry of the user in the list of the contract.
		\param isFound False when the list does not have the user now.
	*/
	virtual bool FindEntry(const QByteArray& contractId, const QByteArray& userId, bool& isFound, int& acceptanceRequired) const = 0;

	/**
		The users of \c userIds the contract addresses now.
	*/
	virtual bool FilterAudience(const QByteArray& contractId, const QByteArrayList& userIds, QByteArrayList& audienceUserIds) const = 0;

	/**
		A page of the users the contract addresses who did not answer it, by ID after \c afterUserId: the offers are sent
		a page at a time.
		\param isAcceptanceRequired	Whether the contract needs the personal acceptance: an entry that sets its own need
									(ContractAudienceEntry::acceptanceRequired) follows it instead.
		\param isAsked				The users who must answer it; else the ones it binds without an answer.
	*/
	virtual bool GetUnansweredUserIds(
				const QByteArray& contractId,
				bool isAcceptanceRequired,
				bool isAsked,
				const QByteArray& afterUserId,
				int count,
				QByteArrayList& userIds) const = 0;

	/**
		The users of \c userIds the contract addresses now who are bound by it: they accepted it, or they need not answer
		and did not refuse it. The servers of the products keep the documents these users gave under the contract in force.
		\param isAcceptanceRequired	Whether the contract needs the personal acceptance; an entry may set its own need.
	*/
	virtual bool FilterBoundAudience(
				const QByteArray& contractId,
				bool isAcceptanceRequired,
				const QByteArrayList& userIds,
				QByteArrayList& boundUserIds) const = 0;

	/**
		The revisions of the lists of the contracts: a revision grows with every change of the list and every answer of a
		user of it, so who keeps something for the users of a list knows when to look at it again. A list never changed
		has the revision 0.
	*/
	virtual bool GetAudienceRevisions(const QByteArrayList& contractIds, QHash<QByteArray, qint64>& revisions) const = 0;

	/**
		Tells that the answers of the users of the list changed: the revision of the list grows.
	*/
	virtual bool TouchAudience(const QByteArray& contractId) = 0;
};


} // namespace imtauth


