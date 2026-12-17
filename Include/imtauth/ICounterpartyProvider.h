// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QList>
#include <QtCore/QString>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtauth
{


/**
	The counterparties of an organization, a portion at a time.
*/
struct CounterpartyListRequest
{
	QByteArray tenantId;
	QByteArray productId;
	/// A part of the name, case ignored; empty for all
	QString text;
	/// Only the ones with a contract signed or in force
	bool activeOnly = false;
	int offset = 0;
	/// -1 for all to the end, 0 for the count only
	int count = -1;
};


/**
	An organization that is a party of contracts of the organization, and what binds them.
*/
struct Counterparty
{
	QByteArray tenantId;
	QString name;
	bool isActive = false;
	/// In the address book of the organization
	bool isInAddressBook = false;
	/// Signed or in force
	int activeContractCount = 0;
	/// Being negotiated or signed
	int pendingContractCount = 0;
	/// Expired, terminated or superseded
	int endedContractCount = 0;
	/// The first contract with it was sent
	QDateTime since;
	/// The last change of a contract with it
	QDateTime lastChangedAt;
};


struct CounterpartyPage
{
	QList<Counterparty> counterparties;
	int totalCount = 0;
};


/**
	The counterparties of an organization: the other organizations of its contracts of a product, with the number of
	the contracts in each state. Drafts, rejected and cancelled contracts bind nothing; the groups of internal contracts
	are no counterparties. Ordered by name, then by ID.
	The cost depends on the number of contracts of the organization, the documents of the contracts are not read.
*/
class ICounterpartyProvider: virtual public istd::IPolymorphic
{
public:
	/**
		\return False if the counterparties could not be read.
	*/
	virtual bool ListCounterparties(const CounterpartyListRequest& request, CounterpartyPage& page) const = 0;
};


} // namespace imtauth


