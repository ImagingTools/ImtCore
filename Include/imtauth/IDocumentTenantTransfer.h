// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>
#include <QtCore/QMap>

// ACF includes
#include <istd/IPolymorphic.h>

// ImtCore includes
#include <imtbase/IOperationContext.h>
#include <imtbase/TenantType.h>


namespace imtauth
{


/**
	Moves the documents of a collection from one space to another: an organization or the personal space of a user.
	The binding of a document to its space gets the new space; the ID, the revisions and the history of the document stay.
	Implemented next to a collection whose documents are bound to their spaces, e.g. by imtauthdb::CDocumentTenantTransferComp.
	\ingroup TenantMembership
*/
class IDocumentTenantTransfer: virtual public istd::IPolymorphic
{
public:
	struct DocumentOwner
	{
		QByteArray tenantId;
		imtbase::TenantType tenantType = imtbase::TT_ORGANIZATION;
		/// The user who created the document; empty if not known
		QByteArray createdByUserId;
	};

	typedef QMap<QByteArray, DocumentOwner> DocumentOwners;

	/**
		Change info of the collection whose documents were moved or bound: true if documents became system documents
		(imtbase::TT_SYSTEM) or stopped being ones, so that the lists of every space hold other documents now.
	*/
	static inline const QByteArray CN_SYSTEM_DOCUMENTS = QByteArrayLiteral("imtauth:IDocumentTenantTransfer::SystemDocuments");

	/**
		Get the space of each document. A document bound to no space, to more than one, or to a kind of space
		that is not known, is not in the result.
		\return False if the spaces could not be read.
	*/
	virtual bool GetDocumentOwners(const QByteArrayList& documentIds, DocumentOwners& owners) const = 0;

	/**
		Get those of the documents that are bound to no space. An ID of no document is among them as well.
		\return False if the bindings could not be read.
	*/
	virtual bool GetUnboundDocuments(const QByteArrayList& documentIds, QByteArrayList& unboundIds) const = 0;

	/**
		Move those of the documents that are in the source space to the target space, in one transaction.
		A document that is no longer in the source space is left as it is.
		\return False if the change failed; nothing is moved then.
	*/
	virtual bool TransferDocuments(
				const QByteArrayList& documentIds,
				const QByteArray& sourceTenantId,
				imtbase::TenantType sourceTenantType,
				const QByteArray& targetTenantId,
				imtbase::TenantType targetTenantType,
				const imtbase::IOperationContext* operationContextPtr = nullptr) = 0;

	/**
		Bind those of the documents that are bound to no space to the target space, in one transaction.
		A document bound to a space meanwhile is left as it is.
		\return False if the change failed; nothing is bound then.
	*/
	virtual bool BindDocuments(
				const QByteArrayList& documentIds,
				const QByteArray& targetTenantId,
				imtbase::TenantType targetTenantType,
				const imtbase::IOperationContext* operationContextPtr = nullptr) = 0;
};


} // namespace imtauth


