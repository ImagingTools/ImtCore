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
	The address book of an organization a portion at a time, searched by the name of the other organization.
*/
struct AddressBookListRequest
{
	QByteArray tenantId;
	// A part of the name of the other organization, case ignored; empty for all
	QString text;
	// Only the rows of these organizations; empty for all
	QByteArrayList partnerIds;
	int offset = 0;
	// -1 for all to the end, 0 for the count only
	int count = -1;
};


struct AddressBookEntry
{
	// The order of the rows
	enum Kind
	{
		K_INCOMING_REQUEST,
		K_OUTGOING_REQUEST,
		K_PARTNER
	};

	Kind kind = K_PARTNER;
	// Of a request
	QByteArray requestId;
	// Of a partner
	QByteArray connectionId;
	QByteArray partnerId;
	// The name of the other organization, its ID when it is not found
	QString partnerName;
	// Whether the organization of the address book set up this partner, whose permission scope it then changes
	bool isSetUpByOrganization = false;
	QString message;
	// When the request was sent or the partner connected, ISO 8601 in UTC; empty when unknown
	QString since;
};


struct AddressBookPage
{
	QList<AddressBookEntry> entries;
	// The rows the search finds, of every portion
	int totalCount = 0;
	// The pending requests to the organization, whatever the search
	int incomingRequestCount = 0;
};


/**
	The address book of an organization as its page shows it: the pending requests to it, then the pending requests it
	sent, then its active partners, each by the name of the other organization. The cost depends on the portion, not on
	the size of the address book.
*/
class IAddressBookProvider: virtual public istd::IPolymorphic
{
public:
	/**
		\return False if the address book could not be read.
	*/
	virtual bool ListAddressBook(const AddressBookListRequest& request, AddressBookPage& page) const = 0;
};


} // namespace imtauth


