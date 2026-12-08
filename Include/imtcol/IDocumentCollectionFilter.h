// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <iser/ISerializable.h>


namespace imtcol
{


class IDocumentCollectionFilter: virtual public iser::ISerializable
{
public:
	enum DocumentState
	{
		DS_ACTIVE,
		DS_INACTIVE,
		DS_DISABLED
	};

	typedef QVector<DocumentState> DocumentStates;

	/**
		ID of the parameter of a selection of the documents that the removal or the restore of a set takes: a document filter
		with the state of the documents of the operation. A database collection of documents selects them as the operation
		takes them, and makes no selection for parameters that the operation refuses. In a selection the parameter alone
		stands for all documents of the state. The removal and the restore of a set take it alone as empty parameters and
		refuse it: only no parameters stand for all documents there. A delegate that takes no sets makes no selection with
		it.
	*/
	static inline const QByteArray SET_OPERATION_PARAM_ID = QByteArrayLiteral("DocumentSetOperation");

	virtual QByteArray GetDocumentId() const = 0;
	virtual void SetDocumentId(const QByteArray& documentId) = 0;
	virtual DocumentStates GetDocumentStates() const = 0;
	virtual bool AddDocumentState(DocumentState state) = 0;
	virtual bool RemoveDocumentState(DocumentState state) = 0;
};


} // namespace imtcol


