// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>
#include <QtCore/QDateTime>
#include <QtCore/QList>
#include <QtCore/QString>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtauth
{


/**
	The users an internal contract binds through its groups: the active members of the organization in one of the groups.
	The groups are the bound ones with the groups below them; the caller expands the tree, an organization has few groups.
*/
struct ContractGroupMemberScope
{
	/// The contract whose answers are read
	QByteArray contractId;
	/// The organization of the groups: only its active members count
	QByteArray tenantId;
	/// The bound groups with every group below them
	QByteArrayList groupIds;
};


/**
	A user of the groups of a contract with its answer.
*/
struct ContractGroupMemberEntry
{
	/// What the user answered, a ContractMemberAnswer
	enum Answer
	{
		A_PENDING = 0,
		A_ACCEPTED,
		A_DECLINED
	};

	QByteArray userId;
	QString userName;
	/// The groups the user is put in, without the ones above them
	QByteArrayList groupIds;
	Answer answer = A_PENDING;
	QDateTime answeredAt;
	/// The reason the user gave with the answer; read for a page only
	QString comment;
};

typedef QList<ContractGroupMemberEntry> ContractGroupMemberEntries;


/**
	A page of the users of the groups of a contract, by name.
*/
struct ContractGroupMemberListRequest
{
	ContractGroupMemberScope scope;
	/// Part of the name of the user
	QString text;
	/// -1 for every answer, else a ContractGroupMemberEntry::Answer
	int answer = -1;
	int offset = 0;
	/// Negative: to the end
	int count = 50;
};


struct ContractGroupMemberPage
{
	ContractGroupMemberEntries entries;
	/// The users the request selects, of every page
	int totalCount = 0;
	/// The users of the groups, whatever the request selects
	int memberCount = 0;
	int acceptedCount = 0;
	int declinedCount = 0;
};


/**
	The users of the groups of the internal contracts, selected, counted and cut in the database: a group can have tens
	of thousands of users. Each call reads with a fixed number of queries, however many users there are.
*/
class IContractGroupMembers: virtual public istd::IPolymorphic
{
public:
	/**
		A page of the users with their answers and the counts of all of them.
		\return False when they could not be read.
	*/
	virtual bool ListMembers(const ContractGroupMemberListRequest& request, ContractGroupMemberPage& page) const = 0;

	/**
		Every user of the groups, by name, without the answers.
		\return False when they could not be read.
	*/
	virtual bool GetMembers(const ContractGroupMemberScope& scope, ContractGroupMemberEntries& members) const = 0;

	/**
		The users of \a userIds that are users of the groups, in no order.
		\return False when they could not be read.
	*/
	virtual bool FilterMembers(const ContractGroupMemberScope& scope, const QByteArrayList& userIds, QByteArrayList& memberIds) const = 0;

	/**
		The users of the groups who did not answer the contract, a portion at a time by their ID.
		\param afterUserId	The last ID of the previous portion; empty for the first one.
		\param count		The most IDs of the portion.
		\return False when they could not be read.
	*/
	virtual bool GetUnansweredMemberIds(const ContractGroupMemberScope& scope, const QByteArray& afterUserId, int count, QByteArrayList& userIds) const = 0;
};


} // namespace imtauth


