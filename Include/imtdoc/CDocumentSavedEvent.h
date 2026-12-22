// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtdoc/CEventBase.h>
#include <istd/IChangeable.h>


namespace imtdoc
{


/**
	\ingroup imtdoc
	\brief Event fired when a document has been saved to its existing collection object.

	Produced by \c TCollectionDocumentServiceWrap::DoSaveDocument when the
	document data is written back to the same collection element.  In
	single-copy mode the event is fired once per workspace that holds the
	same underlying object.
*/
class CDocumentSavedEvent : public CEventBase
{
public:
	CDocumentSavedEvent() = delete;
	CDocumentSavedEvent(
				const QByteArray& workspaceId,
				const QByteArray& documentId,
				const QByteArray& documentTypeId,
				const QString& documentName,
				const QByteArray& documentSourceRef,
				bool isDirty);

	void SetSavedDocumentData(const istd::IChangeableSharedPtr& documentPtr);
	istd::IChangeableSharedPtr GetSavedDocumentData() const;

	// reimplemented (CEventBase)
	virtual QByteArray Type() const override;

private:
	istd::IChangeableSharedPtr m_savedDocumentPtr;
};


} // namespace imtdoc

