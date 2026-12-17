// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QList>
#include <QtCore/QString>

// ACF includes
#include <istd/IPolymorphic.h>

// ImtCore includes
#include <imtauth/IContractAudience.h>


namespace imtauth
{


/**
	The contracts of a user, from every organization, a portion at a time.
*/
struct UserContractListRequest
{
	QByteArray userId;
	/// The groups of the user with their parent groups, of every organization
	QByteArrayList groupIds;
	/// Empty for every product
	QByteArray productId;
	/// Only this contract: whether it is one of the user
	QByteArray contractId;
	/// A part of the number, the name or the organization, case ignored
	QString text;
	/// -1 for every one, else a ContractAudienceEntry::Answer: A_PENDING the ones in force the user did not answer
	int answer = -1;
	int offset = 0;
	/// -1 for all to the end, 0 for the count only
	int count = 50;
};


/**
	A contract of a user and what the user answered.
*/
struct UserContract
{
	QByteArray contractId;
	QByteArray initiatorTenantId;
	QString initiatorName;
	/// The contract addresses the user by its list, else it binds a group of the user only
	bool isInAudience = false;
	ContractAudienceEntry::Answer answer = ContractAudienceEntry::A_PENDING;
	QDateTime answeredAt;
};


struct UserContractPage
{
	QList<UserContract> contracts;
	/// The contracts the request selects, of every portion
	int totalCount = 0;
	/// The contracts in force the user did not answer, whatever the text and the answer of the request
	int unansweredCount = 0;
};


/**
	The contracts of a user: the ones whose list has the user now and the internal ones binding a group of the user in an
	organization the user is a member or the owner of. Only concluded contracts and the ones that ended since: a draft or
	a contract being negotiated asks the user nothing. The ones in force the user did not answer come first, then the
	most recently changed.
	The contracts are found from the user, by the indexes of the lists and of the parties: the cost depends on the number
	of contracts of the user, not of its organizations. The documents of the contracts are not read.
*/
class IUserContractProvider: virtual public istd::IPolymorphic
{
public:
	/**
		\return False if the contracts could not be read.
	*/
	virtual bool ListUserContracts(const UserContractListRequest& request, UserContractPage& page) const = 0;
};


} // namespace imtauth


