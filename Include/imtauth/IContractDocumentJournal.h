// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QList>
#include <QtCore/QString>

// ACF includes
#include <istd/IPolymorphic.h>

// ImtCore includes
#include <imtauth/IContractEventInfo.h>


namespace imtauth
{


/**
	What happened to the documents one party of a contract shares with another one under the contract.
	It is seen by these two parties only.
*/
struct ContractDocumentEvent
{
	/// Given once by the product server: a delivery repeated after a failure records the event once
	QByteArray eventId;
	QByteArray contractId;
	/// One of ET_DOCUMENTS_SHARED, ET_DOCUMENT_SHARES_CHANGED, ET_DOCUMENT_SHARES_REVOKED, ET_DOCUMENT_SHARES_DECLINED, ET_DOCUMENT_SHARES_ACCEPTED
	IContractEventInfo::EventType eventType = IContractEventInfo::ET_DOCUMENTS_SHARED;
	/// The party that acted: the owner of the documents, or the receiving party for a refusal and its taking back
	QByteArray tenantId;
	/// The other party of the shares
	QByteArray peerTenantId;
	QByteArray userId;
	QString userName;
	/// The names of the documents, as the journal shows them
	QString comment;
};


typedef QList<ContractDocumentEvent> ContractDocumentEvents;


inline bool IsContractDocumentEventType(int eventType)
{
	return eventType >= IContractEventInfo::ET_DOCUMENTS_SHARED && eventType <= IContractEventInfo::ET_DOCUMENT_SHARES_ACCEPTED;
}


/**
	Journal of the contracts a product server tells what happened to the shared documents.
	The documents live in the product, the contracts in the authorization server: the events go there.
	\ingroup Tenant
*/
class IContractDocumentJournal: virtual public istd::IPolymorphic
{
public:
	/**
		Record the events of the shares of the product. A journal that cannot be reached drops them and tells so in its log:
		the shares stay as they were changed.
	*/
	virtual void RecordDocumentEvents(const QByteArray& productId, const ContractDocumentEvents& events) = 0;
};


} // namespace imtauth


