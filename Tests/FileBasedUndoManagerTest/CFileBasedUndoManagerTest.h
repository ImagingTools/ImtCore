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
	Integration tests of the file based undo manager of the server, created from its Partitura composition, across a
	restart of the server. A server saves the document at step 5 and changes it to step 7 before it stops; the next server
	restores the document from the files of the first one the way the document service does: it loads the document from
	the collection, stores its state and then initializes the document context.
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
	void RestoreBeforeAttachKeepsSavedStateTest();
	void StepFilesHaveVersionInfoTest();
	void RestoreDocumentStateIsNotSupportedTest();
	void OpenedStateIsStoredAfterRestartTest();
	void MissingStoredStepFileKeepsOpenedStateTest();
	void NewVersionKeepsOpenedStateTest();
	void RestoreAtSavedStateWithNewVersionIsCleanTest();
	void StepFilesHaveUniqueNamesTest();
	void OrphanStepFilesAreRemovedTest();

private:
	/**
		Run a server that saves the document at step 5, changes it to step 7 and undoes \c undoSteps of the changes.
	*/
	void RunUntilStop(int undoSteps) const;
	/**
		Content of the files in the root folder of the undo managers, by path.
	*/
	QMap<QString, QByteArray> ReadStoredFiles() const;
	/**
		Paths of the step files holding the document at \c step.
	*/
	QStringList FindStepFiles(int step) const;
	/**
		Names of the step files in the storage directory of the document.
	*/
	QStringList GetStepFileNames() const;
	/**
		Storage directory of the step files of the document.
	*/
	QString GetStorageDirectoryPath() const;
	/**
		Check if all step files are named \c Step_<n>.
	*/
	static bool HasStepFileNames(const QStringList& fileNames);
	/**
		Number of the step file \c Step_<n>.snapshot; -1 if the file is not named so.
	*/
	static int GetStepNumber(const QString& fileName);

	std::unique_ptr<QTemporaryDir> m_rootFolderPtr;
};
