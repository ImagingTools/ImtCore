// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdoc/Test/CFileBasedUndoManagerTest.h>


// Qt includes
#include <QtCore/QDirIterator>
#include <QtCore/QFile>

// ACF includes
#include <icomp/TModelCompWrap.h>
#include <icomp/TSimComponentWrap.h>
#include <ifile/CFileNameParamComp.h>
#include <ifile/CFileReadArchive.h>
#include <ifile/CFileWriteArchive.h>
#include <ifile/TFileSerializerComp.h>
#include <imod/IObserver.h>
#include <imod/TModelWrap.h>
#include <iser/CArchiveTag.h>
#include <iser/IArchive.h>
#include <iser/ISerializable.h>
#include <istd/CChangeNotifier.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtdoc/CFileBasedUndoManagerComp.h>


namespace
{


const QByteArray s_documentId = "Document";
const QByteArray s_documentTypeId = "TestDocument";
const int s_savedStep = 5;
const int s_lastStep = 7;


/**
	Document of the tests: its content is the step it is at.
*/
class CTestDocument: public iser::ISerializable
{
public:
	int GetStep() const
	{
		return m_step;
	}

	void SetStep(int step)
	{
		istd::CChangeNotifier notifier(this);
		Q_UNUSED(notifier);

		m_step = step;
	}

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override
	{
		static iser::CArchiveTag stepTag("Step", "Step the document is at", iser::CArchiveTag::TT_LEAF);

		istd::CChangeNotifier notifier(archive.IsStoring() ? nullptr : this);
		Q_UNUSED(notifier);

		return archive.TagAndProcess(stepTag, m_step);
	}

private:
	int m_step = 0;
};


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


typedef imod::TModelWrap<CTestDocument> TestDocument;
typedef icomp::TSimSharedComponentPtr<ifile::TFileSerializerComp<ifile::CFileReadArchive, ifile::CFileWriteArchive>> Serializer;
typedef icomp::TSimSharedComponentPtr<ifile::CFileNameParamComp> FolderPath;
// a model like in ImtDocPck: the undo manager saves its history when it notifies a change
typedef icomp::TSimComponentWrap<icomp::TModelCompWrap<imtdoc::CFileBasedUndoManagerComp>> UndoManager;


/**
	The document and its undo manager in one run of the server; a restart is a new run on the same root folder.
	The undo manager is declared after the document, so it detaches from the document before the document is destroyed.
*/
struct SServerRun
{
	/**
		\param collectionStep	the step of the document in the collection, which the run loads the document from.
	*/
	SServerRun(const QString& rootFolderPath, int collectionStep)
	{
		document.SetStep(collectionStep);

		serializer->InsertMultiAttr("FileExtensions", QString("bin"));
		serializer->SetBoolAttr("AutoCreatePath", true);
		serializer->InitComponent();

		rootFolder->SetIntAttr("PathType", ifile::IFileNameParam::PT_DIRECTORY);
		rootFolder->InitComponent();
		rootFolder->SetPath(rootFolderPath);

		undoManager.SetRef("DocumentPersistence", serializer);
		undoManager.SetRef("UndoManagerPersistence", serializer);
		undoManager.SetRef("RootFolder", rootFolder);
		undoManager.InitComponent();
	}

	/**
		Open the document the way the document service does.
	*/
	void Open()
	{
		document.AttachObserver(&undoManager);
		undoManager.StoreDocumentState();
		undoManager.InitializeDocumentContext(s_documentId, s_documentTypeId);
	}

	/**
		Change the document one step at a time up to \c step.
	*/
	void EditTo(int step)
	{
		for (int nextStep = document.GetStep() + 1; nextStep <= step; ++nextStep){
			document.SetStep(nextStep);
		}
	}

	TestDocument document;
	Serializer serializer;
	FolderPath rootFolder;
	UndoManager undoManager;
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

	SServerRun run(m_rootFolderPtr->path(), s_savedStep);
	run.Open();

	QCOMPARE(run.document.GetStep(), s_lastStep);
	QCOMPARE(run.undoManager.GetAvailableUndoSteps(), s_lastStep);
	QCOMPARE(run.undoManager.GetAvailableRedoSteps(), 0);
	QCOMPARE(run.undoManager.GetDocumentChangeFlag(), idoc::IDocumentStateComparator::DCF_DIFFERENT);
}


void CFileBasedUndoManagerTest::UndoToSavedStateAfterRestoreIsCleanTest()
{
	RunUntilStop(0);

	SServerRun run(m_rootFolderPtr->path(), s_savedStep);
	run.Open();

	QVERIFY(run.undoManager.DoUndo(2));
	QCOMPARE(run.document.GetStep(), s_savedStep);
	QCOMPARE(run.undoManager.GetDocumentChangeFlag(), idoc::IDocumentStateComparator::DCF_EQUAL);

	QVERIFY(run.undoManager.DoRedo(1));
	QCOMPARE(run.document.GetStep(), s_savedStep + 1);
	QCOMPARE(run.undoManager.GetDocumentChangeFlag(), idoc::IDocumentStateComparator::DCF_DIFFERENT);
}


void CFileBasedUndoManagerTest::RestoreAtSavedStateIsCleanTest()
{
	RunUntilStop(2);

	SServerRun run(m_rootFolderPtr->path(), s_savedStep);
	run.Open();

	QCOMPARE(run.document.GetStep(), s_savedStep);
	QCOMPARE(run.undoManager.GetAvailableUndoSteps(), s_savedStep);
	QCOMPARE(run.undoManager.GetAvailableRedoSteps(), 2);
	QCOMPARE(run.undoManager.GetDocumentChangeFlag(), idoc::IDocumentStateComparator::DCF_EQUAL);
}


void CFileBasedUndoManagerTest::RestoreKeepsSavedStateWhenCollectionChangedTest()
{
	RunUntilStop(0);

	// the collection was changed to the last step after the server stopped, e.g. by another client
	SServerRun run(m_rootFolderPtr->path(), s_lastStep);
	run.Open();

	QCOMPARE(run.document.GetStep(), s_lastStep);
	QCOMPARE(run.undoManager.GetDocumentChangeFlag(), idoc::IDocumentStateComparator::DCF_DIFFERENT);

	QVERIFY(run.undoManager.DoUndo(2));
	QCOMPARE(run.document.GetStep(), s_savedStep);
	QCOMPARE(run.undoManager.GetDocumentChangeFlag(), idoc::IDocumentStateComparator::DCF_EQUAL);
}


void CFileBasedUndoManagerTest::RestoreChangesDocumentOnceTest()
{
	RunUntilStop(0);
	const QMap<QString, QByteArray> storedFiles = ReadStoredFiles();

	// declared before the run, so it is still alive when the document is destroyed
	CChangeCounter changeCounter;

	SServerRun run(m_rootFolderPtr->path(), s_savedStep);
	run.document.AttachObserver(&changeCounter);
	run.Open();

	// the document goes from the state in the collection to the last step in one change, and the files stay as they were
	QCOMPARE(run.document.GetStep(), s_lastStep);
	QCOMPARE(changeCounter.GetChangeCount(), 1);
	const QMap<QString, QByteArray> restoredFiles = ReadStoredFiles();
	QCOMPARE(restoredFiles.keys(), storedFiles.keys());
	QVERIFY(restoredFiles == storedFiles);

	run.document.DetachObserver(&changeCounter);
}


// private methods

void CFileBasedUndoManagerTest::RunUntilStop(int undoSteps) const
{
	SServerRun run(m_rootFolderPtr->path(), 0);
	run.Open();

	run.EditTo(s_savedStep);
	QVERIFY(run.undoManager.StoreDocumentState());

	run.EditTo(s_lastStep);
	QCOMPARE(run.undoManager.GetAvailableUndoSteps(), s_lastStep);

	if (undoSteps > 0){
		QVERIFY(run.undoManager.DoUndo(undoSteps));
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


I_ADD_TEST(CFileBasedUndoManagerTest);


