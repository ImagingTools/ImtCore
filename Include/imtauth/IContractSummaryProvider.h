// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QList>

// ACF includes
#include <istd/IPolymorphic.h>

// ImtCore includes
#include <imtauth/ContractState.h>
#include <imtauth/IContractInfo.h>


namespace imtauth
{


/**
	A contract as the organization of the request sees it: what a document of a product refers to when it is made under
	the contract (an order of a product, for example).
*/
struct ContractSummary
{
	QByteArray contractId;
	QString number;
	QString name;
	QString typeName;
	/// The state at the time of the answer
	ContractState state = CS_DRAFT;
	/// The parties with their roles in the contract
	IContractInfo::Parties parties;

	/**
		The contract is concluded and did not end: the documents made under it are valid.
	*/
	bool IsConcluded() const
	{
		return state == CS_SIGNED || state == CS_ACTIVE;
	}

	/**
		The text a contract is shown with: its number and its name.
	*/
	QString GetTitle() const
	{
		if (number.isEmpty()){
			return name;
		}

		if (name.isEmpty()){
			return number;
		}

		return number + QStringLiteral(" - ") + name;
	}
};


typedef QList<ContractSummary> ContractSummaries;


/**
	Contracts of the organization of the current request, read on the server of a product.
	\ingroup Tenant
*/
class IContractSummaryProvider: virtual public istd::IPolymorphic
{
public:
	/**
		The contract as the organization of the current request sees it.
		\return False when the contract is unknown to the organization or could not be read.
	*/
	virtual bool GetContractSummary(const QByteArray& contractId, ContractSummary& summary) const = 0;
};


} // namespace imtauth
