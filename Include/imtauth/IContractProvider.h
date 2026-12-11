// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

#include <QtCore/QSet>


// ACF includes
#include <istd/IChangeable.h>

// ImtCore includes
#include <imtauth/IContractInfo.h>
#include <imtauth/IContractPartyPrivateInfo.h>
#include <imtauth/IContractEventInfo.h>
#include <imtauth/IContractMemberAcceptance.h>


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
		The sent contracts with a link of the two organizations.
		\param isReadPtr [optional] False when the contracts could not be read completely.
	*/
	virtual ContractInfoList GetContractsOfPair(const QByteArray& tenantId, const QByteArray& otherTenantId, const QByteArray& productId, bool* isReadPtr = nullptr) const = 0;

	/**
		The contracts that did not end: negotiated, signed or in force.
		\param isReadPtr [optional] False when the contracts could not be read completely.
	*/
	virtual ContractInfoList GetOpenContracts(bool* isReadPtr = nullptr) const = 0;
	/// Contracts whose personal offers can be withdrawn after the replacement takes effect.
	virtual ContractInfoList GetSupersededGroupContracts() const = 0;

	/**
		What the party keeps for itself; an empty record for a party that kept nothing.
		\return Null when the record could not be read.
	*/
	virtual IContractPartyPrivateInfoUniquePtr GetPrivateInfo(const QByteArray& contractId, const QByteArray& tenantId) const = 0;

	/**
		The journal of the contract as the party sees it: the common entries and its own private ones, oldest first.
	*/
	virtual ContractEventInfoList GetEvents(const QByteArray& contractId, const QByteArray& tenantId, bool* isReadPtr = nullptr) const = 0;
	/**
		The answer of a user to an internal contract; null when the user did not answer.
		\param isReadPtr [optional] False when the answer could not be read.
	*/
	virtual IContractMemberAcceptanceUniquePtr GetMemberAcceptance(const QByteArray& contractId, const QByteArray& userId, bool* isReadPtr = nullptr) const = 0;
	/**
		The answers of the users to an internal contract.
		\param isReadPtr [optional] False when the answers could not be read completely.
	*/
	virtual ContractMemberAcceptanceList GetMemberAcceptances(const QByteArray& contractId, bool* isReadPtr = nullptr) const = 0;
	/**
		The active members of the organization in the groups of an internal contract that are bound by it, sorted by the name.
		\return False when they could not be read completely.
	*/
	virtual bool GetContractMembers(const QByteArray& contractId, ContractMembers& members) const = 0;
	/**
		The internal contracts of the organization the user is in a bound group of, concluded and not ended.
		\param isReadPtr [optional] False when the contracts could not be read completely.
	*/
	virtual ContractInfoList GetMemberContracts(const QByteArray& userId, const QByteArray& tenantId, const QByteArray& productId, bool* isReadPtr = nullptr) const = 0;
};


} // namespace imtauth


