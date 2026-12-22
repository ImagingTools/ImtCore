// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdoc/CDocumentDataLoadedEvent.h>


namespace imtdoc
{


// public methods

CDocumentDataLoadedEvent::CDocumentDataLoadedEvent(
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


// reimplemented (CEventBase)

QByteArray CDocumentDataLoadedEvent::Type() const
{
	return QByteArrayLiteral("DocumentDataLoadedEvent");
}


} // namespace imtdoc


