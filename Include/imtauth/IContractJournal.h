// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QList>

// ACF includes
#include <istd/IPolymorphic.h>

// ImtCore includes
#include <imtauth/IContractEventInfo.h>


namespace imtauth
{


/**
	A page of the journal of a contract as one party sees it, the newest records first.
	A private record is seen by the organization that made it and the one it concerns only.
*/
struct ContractEventListRequest
{
	QByteArray contractId;
	/// The party reading the journal
	QByteArray tenantId;
	/// The kinds of the records, IContractEventInfo::EventType; empty for all
	QList<int> eventTypes;
	int offset = 0;
	/// Negative: to the end
	int count = 50;
};


struct ContractEventPage
{
	/// The newest first
	ContractEventInfoList events;
	/// The records the request selects, of every page
	int totalCount = 0;
};


/**
	The journals of the contracts read in the database: a contract with tens of thousands of users gets as many records,
	so neither a page nor a lookup reads the whole journal.
*/
class IContractJournal: virtual public istd::IPolymorphic
{
public:
	/**
		One page with the number of the records it is cut from: two queries, whatever the size of the journal.
	*/
	virtual bool ListEvents(const ContractEventListRequest& request, ContractEventPage& page) const = 0;

	/**
		Whether the journal has a record of the kind made by the organization about the subject, in one query.
		\return False when the journal could not be read.
	*/
	virtual bool FindEvent(
				const QByteArray& contractId,
				const QByteArray& tenantId,
				IContractEventInfo::EventType eventType,
				const QByteArray& subjectId,
				bool& isFound) const = 0;
};


} // namespace imtauth


