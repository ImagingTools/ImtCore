// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdoc/CDocumentServiceComp.h>


// Qt includes
#include <QtCore/QDir>
#include <QtCore/QDirIterator>
#include <QtCore/QFileInfo>
#include <QtCore/QStringList>


namespace imtdoc
{


// protected methods

IDocumentService::OperationStatus CDocumentServiceComp::CloseDocumentInternal(
			const QByteArray& workspaceId,
			const QByteArray& documentId)
{
	OperationStatus status = BaseClass::CloseDocumentInternal(workspaceId, documentId);

	if (status != OS_OK){
		return status;
	}

	{
		QMutexLocker locker(&m_mutex);

		// The document is still held by other workspaces
		if (m_documents.contains(documentId)){
			return status;
		}

		RemoveUndoManagerDocumentDirectory(documentId);
	}

	return status;
}


// private methods

void CDocumentServiceComp::RemoveUndoManagerDocumentDirectory(const QByteArray& documentId) const
{
	if (!m_undoManagerFolderCompPtr.IsValid() || documentId.isEmpty()){
		return;
	}

	const QString rootFolderPath = m_undoManagerFolderCompPtr->GetPath();
	if (rootFolderPath.isEmpty()){
		return;
	}

	QDir rootDirectory(rootFolderPath);
	if (!rootDirectory.exists()){
		return;
	}

	const QString documentDirectoryName(documentId);
	QStringList directoriesToRemove;
	QDirIterator it(rootFolderPath, QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
	while (it.hasNext()){
		const QString directoryPath = it.next();
		if (QFileInfo(directoryPath).fileName() != documentDirectoryName){
			continue;
		}

		directoriesToRemove.push_back(directoryPath);
	}

	for (const QString& directoryPath : directoriesToRemove){
		QDir(directoryPath).removeRecursively();
	}
}


} // namespace imtdoc
