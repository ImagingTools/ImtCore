// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QMap>
#include <QtCore/QObject>
#include <QtCore/QTemporaryDir>
#include <QtTest/QtTest>


/**
	Tests of CFileBasedUndoManagerComp across a restart of the server. A server saves the document at step 5 and changes it
	to step 7 before it stops; the next server restores the document from the files of the first one the way the document
	service does: it loads the document from the collection, stores its state and then initializes the document context.
*/
class CFileBasedUndoManagerTest: public QObject
{
	Q_OBJECT
private slots:
	void init();
	void cleanup();

	void RestoredUnsavedChangesAreDirtyTest();
	void UndoToSavedStateAfterRestoreIsCleanTest();
	void RestoreAtSavedStateIsCleanTest();
	void RestoreKeepsSavedStateWhenCollectionChangedTest();
	void RestoreChangesDocumentOnceTest();

private:
	/**
		Run a server that saves the document at step 5, changes it to step 7 and undoes \c undoSteps of the changes.
	*/
	void RunUntilStop(int undoSteps) const;
	/**
		Content of the files in the root folder of the undo managers, by path.
	*/
	QMap<QString, QByteArray> ReadStoredFiles() const;

	std::unique_ptr<QTemporaryDir> m_rootFolderPtr;
};


