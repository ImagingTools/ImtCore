// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>

// ACF includes
#include <istd/IPolymorphic.h>

// ImtCore includes
#include <imtbase/TenantType.h>


namespace imtdb
{


/**
	Queries on the bindings of the documents of a collection to their spaces (the table "TenantEntityBindings").
*/
class ISqlTenantBindingDelegate: virtual public istd::IPolymorphic
{
public:
	static const QByteArray s_entityIdColumn;
	static const QByteArray s_tenantIdColumn;
	static const QByteArray s_tenantTypeColumn;
	static const QByteArray s_createdByUserIdColumn;

	/**
		Query of the bindings of the documents, with the columns named by the static members; empty if the collection binds no document.
	*/
	virtual QByteArray CreateDocumentBindingsQuery(const QByteArrayList& documentIds) const = 0;

	/**
		Query moving those of the documents bound to the source space to the target space; empty if the collection binds no document.
	*/
	virtual QByteArray CreateDocumentTransferQuery(
				const QByteArrayList& documentIds,
				const QByteArray& sourceTenantId,
				imtbase::TenantType sourceTenantType,
				const QByteArray& targetTenantId,
				imtbase::TenantType targetTenantType) const = 0;
};


} // namespace imtdb


