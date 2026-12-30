// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>
#include <QtCore/QList>
#include <QtCore/QString>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtauth
{


/**
	The organizations an organization may invite to a contract, a portion at a time.
*/
struct ContractPartyCandidateListRequest
{
	QByteArray tenantId;
	QByteArray productId;
	// A part of the name, case ignored; empty for all
	QString text;
	// The organizations not to offer, such as the parties already chosen
	QByteArrayList excludedTenantIds;
	int offset = 0;
	// -1 for all to the end, 0 for the count only
	int count = -1;
};


struct ContractPartyCandidate
{
	QByteArray tenantId;
	QString tenantName;
	// In the address book of the organization; otherwise a party of one of its concluded contracts
	bool isInAddressBook = false;
};


struct ContractPartyCandidatePage
{
	QList<ContractPartyCandidate> candidates;
	int totalCount = 0;
};


/**
	Candidates for the parties of a contract: the active organizations of the address book of an organization and the
	other parties of its contracts signed or in force, by name.
	The cost depends on the number of partners of the organization, not on the number of organizations or contracts.
*/
class IContractPartyCandidateProvider: virtual public istd::IPolymorphic
{
public:
	/**
		\return False if the candidates could not be read.
	*/
	virtual bool ListPartyCandidates(const ContractPartyCandidateListRequest& request, ContractPartyCandidatePage& page) const = 0;
};


} // namespace imtauth


