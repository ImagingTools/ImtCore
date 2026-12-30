// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CFileBasedUndoManagerTest.h"


// Qt includes
#include <QtCore/QDir>
#include <QtCore/QDirIterator>
#include <QtCore/QFile>
#include <QtCore/QRegularExpression>

// ACF includes
#include <ifile/IFileNameParam.h>
#include <imod/IModel.h>
#include <imod/IObserver.h>
#include <ipackage/CComponentAccessor.h>
#include <iprm/CTextParam.h>
#include <iprm/ITextParam.h>
#include <iser/CMemoryReadArchive.h>
#include <iser/IVersionInfo.h>
#include <istd/TDelPtr.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtdoc/IPersistentUndoManager.h>


namespace
{


const QByteArray s_documentId = "Document";
const QByteArray s_documentTypeId = "TestDocument";
const int s_savedStep = 5;
const int s_lastStep = 7;
// configured in the VersionInfo element of the registry
const int s_versionId = 1024;
const quint32 s_versionNumber = 1;
const QString s_registryName = QStringLiteral("FileBasedUndoManagerTest");
// the same registry with version number 2, as a newer version of the application
const QString s_newVersionRegistryName = QStringLiteral("FileBasedUndoManagerNewVersionTest");


/**
	Counts the changes of the observed document.
*/
class CChangeCounter: public imod::IObserver
{
public:
	int GetChangeCount() const
	{
		return m_changeCount;
	}

	// reimplemented (imod::IObserver)
	virtual bool IsModelAttached(const imod::IModel* modelPtr) const override
	{
		return (modelPtr != nullptr) && (modelPtr == m_modelPtr);
	}

	virtual bool OnModelAttached(imod::IModel* modelPtr, istd::IChangeable::ChangeSet& changeMask) override
	{
		m_modelPtr = modelPtr;
		changeMask = istd::IChangeable::GetAllChanges();

		return true;
	}

	virtual bool OnModelDetached(imod::IModel* modelPtr) override
	{
		if (modelPtr != m_modelPtr){
			return false;
		}

		m_modelPtr = nullptr;

		return true;
	}

	virtual void BeforeUpdate(imod::IModel* /*modelPtr*/) override
	{
	}

	virtual void AfterUpdate(imod::IModel* /*modelPtr*/, const istd::IChangeable::ChangeSet& /*changeSet*/) override
	{
		++m_changeCount;
	}

private:
	imod::IModel* m_modelPtr = nullptr;
	int m_changeCount = 0;
};


/**
	The document and its undo manager in one run of the server, created from the Partitura composition of the test; a
	restart is a new run on the same root folder. The content of the document is the step it is at.
*/
class CServerRun
{
public:
	/**
		\param collectionStep	the step of the document in the collection, which the run loads the document from.
		\param registryName		the Partitura composition of the server.
	*/
	CServerRun(const QString& rootFolderPath, int collectionStep, const QString& registryName = s_registryName)
	{
		const QString imtCorePath = qEnvironmentVariable("IMTCOREDIR");
		const QString registryFile = imtCorePath + QStringLiteral("/Tests/FileBasedUndoManagerTest/Partitura/%1.acc").arg(registryName);
		const QString configFile = imtCorePath + QStringLiteral("/Config/ImtCoreTest.awc");

		m_accessorPtr.SetPtr(new ipackage::CComponentAccessor(registryFile, configFile));

		m_documentPtr = m_accessorPtr->GetComponentInterface<iprm::ITextParam>(QByteArrayLiteral("Document"));
		m_undoManagerPtr = m_accessorPtr->GetComponentInterface<imtdoc::IPersistentUndoManager>(QByteArrayLiteral("UndoManager"));

		ifile::IFileNameParam* rootFolderPtr = m_accessorPtr->GetComponentInterface<ifile::IFileNameParam>(QByteArrayLiteral("RootFolder"));
		if (rootFolderPtr != nullptr){
			rootFolderPtr->SetPath(rootFolderPath);
		}

		if (m_documentPtr != nullptr){
			SetStep(collectionStep);
		}
	}

	~CServerRun()
	{
		// the undo manager detaches from the document before the composition is destroyed
		imod::IModel* documentModelPtr = GetDocumentModel();
		imod::IObserver* undoManagerObserverPtr = dynamic_cast<imod::IObserver*>(m_undoManagerPtr);
		if ((documentModelPtr != nullptr) && (undoManagerObserverPtr != nullptr) && documentModelPtr->IsAttached(undoManagerObserverPtr)){
			documentModelPtr->DetachObserver(undoManagerObserverPtr);
		}

		m_accessorPtr.Reset();
	}

	bool IsValid() const
	{
		return (m_documentPtr != nullptr) && (GetDocumentModel() != nullptr) && (m_undoManagerPtr != nullptr);
	}

	imod::IModel* GetDocumentModel() const
	{
		return dynamic_cast<imod::IModel*>(m_documentPtr);
	}

	imtdoc::IPersistentUndoManager& GetUndoManager() const
	{
		return *m_undoManagerPtr;
	}

	int GetStep() const
	{
		return m_documentPtr->GetText().toInt();
	}

	void SetStep(int step)
	{
		m_documentPtr->SetText(QString::number(step));
	}

	/**
		Attach the undo manager to the document.
	*/
	void Attach()
	{
		GetDocumentModel()->AttachObserver(dynamic_cast<imod::IObserver*>(m_undoManagerPtr));
	}

	/**
		Open the document the way the document service does.
	*/
	void Open()
	{
		Attach();
		m_undoManagerPtr->StoreDocumentState();
		m_undoManagerPtr->InitializeDocumentContext(s_documentId, s_documentTypeId);
	}

	/**
		Change the document one step at a time up to \c step.
	*/
	void EditTo(int step)
	{
		for (int nextStep = GetStep() + 1; nextStep <= step; ++nextStep){
			SetStep(nextStep);
		}
	}

private:
	istd::TDelPtr<ipackage::CComponentAccessor> m_accessorPtr;
	iprm::ITextParam* m_documentPtr = nullptr;
	imtdoc::IPersistentUndoManager* m_undoManagerPtr = nullptr;
};


} // namespace


// private slots

void CFileBasedUndoManagerTest::init()
{
	m_rootFolderPtr.reset(new QTemporaryDir);
	QVERIFY(m_rootFolderPtr->isValid());
}


void CFileBasedUndoManagerTest::cleanup()
{
	m_rootFolderPtr.reset();
}


void CFileBasedUndoManagerTest::RestoredUnsavedChangesAreDirtyTest()
{
	RunUntilStop(0);

	CServerRun run(m_rootFolderPtr->path(), s_savedStep);
	QVERIFY(run.IsValid());
	run.Open();

	QCOMPARE(run.GetStep(), s_lastStep);
	QCOMPARE(run.GetUndoManager().GetAvailableUndoSteps(), s_lastStep);
	QCOMPARE(run.GetUndoManager().GetAvailableRedoSteps(), 0);
	QCOMPARE(run.GetUndoManager().GetDocumentChangeFlag(), idoc::IDocumentStateComparator::DCF_DIFFERENT);
}


void CFileBasedUndoManagerTest::UndoToSavedStateAfterRestoreIsCleanTest()
{
	RunUntilStop(0);

	CServerRun run(m_rootFolderPtr->path(), s_savedStep);
	QVERIFY(run.IsValid());
	run.Open();

	QVERIFY(run.GetUndoManager().DoUndo(2));
	QCOMPARE(run.GetStep(), s_savedStep);
	QCOMPARE(run.GetUndoManager().GetDocumentChangeFlag(), idoc::IDocumentStateComparator::DCF_EQUAL);

	QVERIFY(run.GetUndoManager().DoRedo(1));
	QCOMPARE(run.GetStep(), s_savedStep + 1);
	QCOMPARE(run.GetUndoManager().GetDocumentChangeFlag(), idoc::IDocumentStateComparator::DCF_DIFFERENT);
}


void CFileBasedUndoManagerTest::RestoreAtSavedStateIsCleanTest()
{
	RunUntilStop(2);

	CServerRun run(m_rootFolderPtr->path(), s_savedStep);
	QVERIFY(run.IsValid());
	run.Open();

	QCOMPARE(run.GetStep(), s_savedStep);
	QCOMPARE(run.GetUndoManager().GetAvailableUndoSteps(), s_savedStep);
	QCOMPARE(run.GetUndoManager().GetAvailableRedoSteps(), 2);
	QCOMPARE(run.GetUndoManager().GetDocumentChangeFlag(), idoc::IDocumentStateComparator::DCF_EQUAL);
}


void CFileBasedUndoManagerTest::RestoreKeepsSavedStateWhenCollectionChangedTest()
{
	RunUntilStop(0);

	// the collection was changed to the last step after the server stopped, e.g. by another client
	CServerRun run(m_rootFolderPtr->path(), s_lastStep);
	QVERIFY(run.IsValid());
	run.Open();

	QCOMPARE(run.GetStep(), s_lastStep);
	QCOMPARE(run.GetUndoManager().GetDocumentChangeFlag(), idoc::IDocumentStateComparator::DCF_DIFFERENT);

	QVERIFY(run.GetUndoManager().DoUndo(2));
	QCOMPARE(run.GetStep(), s_savedStep);
	QCOMPARE(run.GetUndoManager().GetDocumentChangeFlag(), idoc::IDocumentStateComparator::DCF_EQUAL);
}


void CFileBasedUndoManagerTest::RestoreChangesDocumentOnceTest()
{
	RunUntilStop(0);
	const QMap<QString, QByteArray> storedFiles = ReadStoredFiles();

	// declared before the run, so it is still alive when the document is destroyed
	CChangeCounter changeCounter;

	CServerRun run(m_rootFolderPtr->path(), s_savedStep);
	QVERIFY(run.IsValid());
	run.GetDocumentModel()->AttachObserver(&changeCounter);
	run.Open();

	// the document goes from the state in the collection to the last step in one change, and the files stay as they were
	QCOMPARE(run.GetStep(), s_lastStep);
	QCOMPARE(changeCounter.GetChangeCount(), 1);
	const QMap<QString, QByteArray> restoredFiles = ReadStoredFiles();
	QCOMPARE(restoredFiles.keys(), storedFiles.keys());
	QVERIFY(restoredFiles == storedFiles);

	run.GetDocumentModel()->DetachObserver(&changeCounter);
}


void CFileBasedUndoManagerTest::RestoreBeforeAttachKeepsSavedStateTest()
{
	RunUntilStop(0);

	// the history is loaded while no document is observed: the stored state is restored when the document is attached
	CServerRun run(m_rootFolderPtr->path(), s_lastStep);
	QVERIFY(run.IsValid());
	run.GetUndoManager().InitializeDocumentContext(s_documentId, s_documentTypeId);
	QVERIFY(!run.GetUndoManager().HasStoredDocumentState());

	run.Attach();

	QCOMPARE(run.GetStep(), s_lastStep);
	QVERIFY(run.GetUndoManager().HasStoredDocumentState());
	QCOMPARE(run.GetUndoManager().GetDocumentChangeFlag(), idoc::IDocumentStateComparator::DCF_DIFFERENT);

	run.SetStep(s_savedStep);
	QCOMPARE(run.GetUndoManager().GetDocumentChangeFlag(), idoc::IDocumentStateComparator::DCF_EQUAL);
}


void CFileBasedUndoManagerTest::StepFilesHaveVersionInfoTest()
{
	RunUntilStop(0);

	const QMap<QString, QByteArray> storedFiles = ReadStoredFiles();
	int snapshotCount = 0;
	for (QMap<QString, QByteArray>::const_iterator fileIter = storedFiles.constBegin(); fileIter != storedFiles.constEnd(); ++fileIter){
		if (!fileIter.key().endsWith(QStringLiteral(".snapshot"))){
			continue;
		}

		++snapshotCount;

		const QByteArray& data = fileIter.value();
		iser::CMemoryReadArchive archive(data.constData(), int(data.size()));
		QVERIFY2(archive.IsValid(), qPrintable(fileIter.key()));

		quint32 versionNumber = iser::IVersionInfo::UnknownVersion;
		QVERIFY2(archive.GetVersionInfo().GetVersionNumber(s_versionId, versionNumber), qPrintable(fileIter.key()));
		QCOMPARE(versionNumber, s_versionNumber);
	}

	QVERIFY(snapshotCount > 0);
}


void CFileBasedUndoManagerTest::RestoreDocumentStateIsNotSupportedTest()
{
	CServerRun run(m_rootFolderPtr->path(), 0);
	QVERIFY(run.IsValid());
	run.Open();

	run.EditTo(s_savedStep);
	QVERIFY(run.GetUndoManager().StoreDocumentState());
	run.EditTo(s_lastStep);
	const QMap<QString, QByteArray> storedFiles = ReadStoredFiles();

	// the document, its history and the stored state stay as they are
	QVERIFY(!run.GetUndoManager().RestoreDocumentState());
	QCOMPARE(run.GetStep(), s_lastStep);
	QCOMPARE(run.GetUndoManager().GetAvailableUndoSteps(), s_lastStep);
	QCOMPARE(run.GetUndoManager().GetAvailableRedoSteps(), 0);
	QVERIFY(run.GetUndoManager().HasStoredDocumentState());
	QCOMPARE(run.GetUndoManager().GetDocumentChangeFlag(), idoc::IDocumentStateComparator::DCF_DIFFERENT);
	QVERIFY(ReadStoredFiles() == storedFiles);

	QVERIFY(run.GetUndoManager().DoUndo(s_lastStep - s_savedStep));
	QCOMPARE(run.GetStep(), s_savedStep);
	QCOMPARE(run.GetUndoManager().GetDocumentChangeFlag(), idoc::IDocumentStateComparator::DCF_EQUAL);
}


void CFileBasedUndoManagerTest::OpenedStateIsStoredAfterRestartTest()
{
	const int editedStep = 3;
	{
		// the document is changed without being saved, so no step holds its stored state when it is opened
		CServerRun run(m_rootFolderPtr->path(), 0);
		QVERIFY(run.IsValid());
		run.Open();
		run.EditTo(editedStep);
	}

	// the collection was changed after the server stopped, e.g. by another client
	const int collectionStep = 2;
	CServerRun run(m_rootFolderPtr->path(), collectionStep);
	QVERIFY(run.IsValid());
	run.Open();

	QCOMPARE(run.GetStep(), editedStep);
	QCOMPARE(run.GetUndoManager().GetDocumentChangeFlag(), idoc::IDocumentStateComparator::DCF_DIFFERENT);

	// the stored state is the state the document was opened with before the restart, not the one in the collection
	QVERIFY(run.GetUndoManager().DoUndo(1));
	QCOMPARE(run.GetStep(), collectionStep);
	QCOMPARE(run.GetUndoManager().GetDocumentChangeFlag(), idoc::IDocumentStateComparator::DCF_DIFFERENT);

	QVERIFY(run.GetUndoManager().DoUndo(collectionStep));
	QCOMPARE(run.GetStep(), 0);
	QCOMPARE(run.GetUndoManager().GetDocumentChangeFlag(), idoc::IDocumentStateComparator::DCF_EQUAL);
}


void CFileBasedUndoManagerTest::MissingStoredStepFileKeepsOpenedStateTest()
{
	RunUntilStop(0);

	const QStringList storedStepFiles = FindStepFiles(s_savedStep);
	QVERIFY(!storedStepFiles.isEmpty());
	for (const QString& filePath : storedStepFiles){
		QVERIFY(QFile::remove(filePath));
	}

	// the stored state cannot be loaded, so the document keeps the state stored when it was opened
	CServerRun run(m_rootFolderPtr->path(), s_lastStep);
	QVERIFY(run.IsValid());
	run.Open();

	QCOMPARE(run.GetStep(), s_lastStep);
	QCOMPARE(run.GetUndoManager().GetAvailableUndoSteps(), s_lastStep);
	QCOMPARE(run.GetUndoManager().GetDocumentChangeFlag(), idoc::IDocumentStateComparator::DCF_EQUAL);

	QVERIFY(run.GetUndoManager().DoUndo(1));
	QCOMPARE(run.GetStep(), s_lastStep - 1);
	QCOMPARE(run.GetUndoManager().GetDocumentChangeFlag(), idoc::IDocumentStateComparator::DCF_DIFFERENT);
}


void CFileBasedUndoManagerTest::NewVersionKeepsOpenedStateTest()
{
	RunUntilStop(0);

	// the step files are written by the older version, so the state stored when the document is opened is kept
	CServerRun run(m_rootFolderPtr->path(), s_savedStep, s_newVersionRegistryName);
	QVERIFY(run.IsValid());
	run.Open();

	QCOMPARE(run.GetStep(), s_lastStep);
	QCOMPARE(run.GetUndoManager().GetDocumentChangeFlag(), idoc::IDocumentStateComparator::DCF_DIFFERENT);

	QVERIFY(run.GetUndoManager().DoUndo(2));
	QCOMPARE(run.GetStep(), s_savedStep);
	QCOMPARE(run.GetUndoManager().GetDocumentChangeFlag(), idoc::IDocumentStateComparator::DCF_EQUAL);

	QVERIFY(run.GetUndoManager().DoUndo(1));
	QCOMPARE(run.GetStep(), s_savedStep - 1);
	QCOMPARE(run.GetUndoManager().GetDocumentChangeFlag(), idoc::IDocumentStateComparator::DCF_DIFFERENT);
}


void CFileBasedUndoManagerTest::RestoreAtSavedStateWithNewVersionIsCleanTest()
{
	RunUntilStop(2);

	CServerRun run(m_rootFolderPtr->path(), s_savedStep, s_newVersionRegistryName);
	QVERIFY(run.IsValid());
	run.Open();

	QCOMPARE(run.GetStep(), s_savedStep);
	QCOMPARE(run.GetUndoManager().GetDocumentChangeFlag(), idoc::IDocumentStateComparator::DCF_EQUAL);
}


void CFileBasedUndoManagerTest::StepFilesHaveUniqueNamesTest()
{
	{
		// undo, redo and changes after an undo write step files outside of the order of the changes
		CServerRun run(m_rootFolderPtr->path(), 0);
		QVERIFY(run.IsValid());
		run.Open();

		run.EditTo(s_savedStep);
		QVERIFY(run.GetUndoManager().StoreDocumentState());
		run.EditTo(s_lastStep);
		QVERIFY(run.GetUndoManager().DoUndo(2));
		QVERIFY(run.GetUndoManager().DoRedo(1));
		QVERIFY(HasStepFileNames(GetStepFileNames()));

		run.SetStep(20);
		QVERIFY(run.GetUndoManager().DoUndo(1));
		QVERIFY(HasStepFileNames(GetStepFileNames()));
	}

	// after a restart the numbers continue after the ones of the history
	const QStringList storedFileNames = GetStepFileNames();

	CServerRun run(m_rootFolderPtr->path(), s_savedStep);
	QVERIFY(run.IsValid());
	run.Open();
	run.SetStep(10);
	run.SetStep(11);

	int maxStoredStepNumber = -1;
	for (const QString& fileName : storedFileNames){
		maxStoredStepNumber = qMax(maxStoredStepNumber, GetStepNumber(fileName));
	}

	const QStringList fileNames = GetStepFileNames();
	QVERIFY(HasStepFileNames(fileNames));
	int newFileCount = 0;
	for (const QString& fileName : fileNames){
		if (!storedFileNames.contains(fileName)){
			QVERIFY2(GetStepNumber(fileName) > maxStoredStepNumber, qPrintable(fileName));
			++newFileCount;
		}
	}

	QVERIFY(newFileCount > 0);
}


void CFileBasedUndoManagerTest::OrphanStepFilesAreRemovedTest()
{
	RunUntilStop(0);

	const QStringList storedFileNames = GetStepFileNames();
	QVERIFY(!storedFileNames.isEmpty());

	// step files the history does not refer to, e.g. left by a server that stopped before it saved its history
	QDir storageDirectory(GetStorageDirectoryPath());
	const QStringList orphanFileNames = {QStringLiteral("Step_1000.snapshot"), QStringLiteral("Undo_3_1.snapshot")};
	for (const QString& fileName : orphanFileNames){
		QFile file(storageDirectory.filePath(fileName));
		QVERIFY(file.open(QIODevice::WriteOnly));
		QVERIFY(file.write("orphan") > 0);
	}

	CServerRun run(m_rootFolderPtr->path(), s_savedStep);
	QVERIFY(run.IsValid());
	run.Open();

	QCOMPARE(GetStepFileNames(), storedFileNames);

	// the history still has all of its steps
	QCOMPARE(run.GetStep(), s_lastStep);
	QVERIFY(run.GetUndoManager().DoUndo(s_lastStep));
	QCOMPARE(run.GetStep(), 0);
}


// private methods

void CFileBasedUndoManagerTest::RunUntilStop(int undoSteps) const
{
	CServerRun run(m_rootFolderPtr->path(), 0);
	QVERIFY(run.IsValid());
	run.Open();

	run.EditTo(s_savedStep);
	QVERIFY(run.GetUndoManager().StoreDocumentState());

	run.EditTo(s_lastStep);
	QCOMPARE(run.GetUndoManager().GetAvailableUndoSteps(), s_lastStep);

	if (undoSteps > 0){
		QVERIFY(run.GetUndoManager().DoUndo(undoSteps));
	}
}


QMap<QString, QByteArray> CFileBasedUndoManagerTest::ReadStoredFiles() const
{
	QMap<QString, QByteArray> retVal;

	QDirIterator fileIterator(m_rootFolderPtr->path(), QDir::Files, QDirIterator::Subdirectories);
	while (fileIterator.hasNext()){
		QFile file(fileIterator.next());
		if (file.open(QIODevice::ReadOnly)){
			retVal.insert(file.fileName(), file.readAll());
		}
	}

	return retVal;
}


QStringList CFileBasedUndoManagerTest::FindStepFiles(int step) const
{
	QStringList retVal;

	const QMap<QString, QByteArray> storedFiles = ReadStoredFiles();
	for (QMap<QString, QByteArray>::const_iterator fileIter = storedFiles.constBegin(); fileIter != storedFiles.constEnd(); ++fileIter){
		if (!fileIter.key().endsWith(QStringLiteral(".snapshot"))){
			continue;
		}

		const QByteArray& data = fileIter.value();
		iser::CMemoryReadArchive archive(data.constData(), int(data.size()));
		iprm::CTextParam document;
		if (archive.IsValid() && document.Serialize(archive) && (document.GetText() == QString::number(step))){
			retVal.append(fileIter.key());
		}
	}

	return retVal;
}


QStringList CFileBasedUndoManagerTest::GetStepFileNames() const
{
	return QDir(GetStorageDirectoryPath()).entryList(QStringList() << QStringLiteral("*.snapshot"), QDir::Files);
}


QString CFileBasedUndoManagerTest::GetStorageDirectoryPath() const
{
	return QDir(m_rootFolderPtr->path()).filePath(QString::fromUtf8(s_documentTypeId) + QStringLiteral("/") + QString::fromUtf8(s_documentId));
}


bool CFileBasedUndoManagerTest::HasStepFileNames(const QStringList& fileNames)
{
	for (const QString& fileName : fileNames){
		if (GetStepNumber(fileName) < 0){
			qDebug() << "Unexpected step file name:" << fileName;

			return false;
		}
	}

	return true;
}


int CFileBasedUndoManagerTest::GetStepNumber(const QString& fileName)
{
	static const QRegularExpression stepFileNameExpression(QStringLiteral("^Step_(\\d+)\\.snapshot$"));

	const QRegularExpressionMatch match = stepFileNameExpression.match(fileName);

	return match.hasMatch() ? match.captured(1).toInt() : -1;
}


I_ADD_TEST(CFileBasedUndoManagerTest);
