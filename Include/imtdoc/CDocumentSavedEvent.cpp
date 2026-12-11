// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdoc/CDocumentSavedEvent.h>


namespace imtdoc
{


// public methods

CDocumentSavedEvent::CDocumentSavedEvent(
	const QByteArray& workspaceId,
	const QByteArray& documentId,
	const QByteArray& documentTypeId,
	const QString& documentName,
	const QByteArray& documentSourceRef,
	bool isDirty)
{
	m_workspaceId = workspaceId;
	m_documentId = documentId;
	m_documentTypeId = documentTypeId;
	m_documentName = documentName;
	m_documentSourceRef = documentSourceRef;
	m_isDirty = isDirty;
}


void CDocumentSavedEvent::SetSavedDocumentData(const istd::IChangeableSharedPtr& documentPtr)
{
	m_savedDocumentPtr = documentPtr;
}


istd::IChangeableSharedPtr CDocumentSavedEvent::GetSavedDocumentData() const
{
	return m_savedDocumentPtr;
}


// reimplemented (CEventBase)

QByteArray CDocumentSavedEvent::Type() const
{
	return QByteArrayLiteral("DocumentSavedEvent");
}


} // namespace imtdoc

