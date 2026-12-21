// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>
#include <QtCore/QMap>

// ACF includes
#include <istd/IPolymorphic.h>

// ImtCore includes
#include <imtbase/IOperationContext.h>


namespace imtauth
{


/**
	Publishes the documents of a collection to all users and organizations. A public document keeps its owner, the space
	it is bound to, and the owner keeps all its rights; the publication gives the others access to it:
	- they see it in the lists of the sharing scopes "All" and "Accessible" and read it,
	- they edit it if it is not read-only,
	- they remove it if it is removable; the removal removes the document for everyone.
	The removal of a document ends its publication.
	Implemented next to a collection whose documents are bound to their spaces, e.g. by imtauthdb::CDocumentPublicationComp.
	\ingroup TenantMembership
*/
class IDocumentPublication: virtual public istd::IPolymorphic
{
public:
	struct PublicationInfo
	{
		/// The others only read the document
		bool isReadOnly = true;
		/// The others remove the document, for everyone
		bool isRemovable = false;
	};

	typedef QMap<QByteArray, PublicationInfo> Publications;

	/**
		Get the publication of each of the documents. A document that is not public is not in the result.
		\return False if the publications could not be read.
	*/
	virtual bool GetPublications(const QByteArrayList& documentIds, Publications& publications) const = 0;

	/**
		Publish the documents, or change the publication of the public ones, in one statement.
		\return False if the change failed; nothing is changed then.
	*/
	virtual bool PublishDocuments(
				const QByteArrayList& documentIds,
				const PublicationInfo& publicationInfo,
				const imtbase::IOperationContext* operationContextPtr = nullptr) = 0;

	/**
		End the publication of the documents: only their owners and the spaces they are shared with see them again.
		\return False if the change failed; nothing is changed then.
	*/
	virtual bool WithdrawDocuments(const QByteArrayList& documentIds, const imtbase::IOperationContext* operationContextPtr = nullptr) = 0;
};


} // namespace imtauth


