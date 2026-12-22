// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdoc/CFileBasedUndoManagerComp.h>


// Qt includes
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QSet>

// ACF includes
#include <istd/CChangeGroup.h>
#include <istd/CChangeNotifier.h>
#include <iser/IArchive.h>
#include <iser/CArchiveTag.h>
#include <iser/CMemoryReadArchive.h>
#include <iser/CMemoryWriteArchive.h>


namespace imtdoc
{


static const istd::IChangeable::ChangeSet s_undoChangeSet(istd::IChangeable::CF_NO_UNDO, "UNDO");
static const QString s_snapshotFileExtension("snapshot");


namespace
{


/**
	Memory archive whose bytes are taken without a copy.
*/
class CSnapshotArchive: public iser::CMemoryWriteArchive
{
public:
	explicit CSnapshotArchive(const iser::IVersionInfo* versionInfoPtr)
	:	iser::CMemoryWriteArchive(versionInfoPtr)
	{
	}

	const QByteArray& GetData() const
	{
		return m_dataBuffer;
	}
};


} // namespace


// public methods

CFileBasedUndoManagerComp::CFileBasedUndoManagerComp()
:m_nextStepNumber(0),
	m_isStoredStatePending(false),
	m_isBeginStateStored(false),
	m_isBlocked(false),
	m_isDestroying(false),
	m_isInitialized(false),
	m_modelObserver(*this)
{
}


// reimplemented (idoc::IUndoManager)

int CFileBasedUndoManagerComp::GetAvailableUndoSteps() const
{
	return m_undoList.size();
}


int CFileBasedUndoManagerComp::GetAvailableRedoSteps() const
{
	return m_redoList.size();
}


QString CFileBasedUndoManagerComp::GetUndoLevelDescription(int stepIndex) const
{
	if ((stepIndex > 0) && (stepIndex <= m_undoList.size())){
		return m_undoList[m_undoList.size() - stepIndex]->description;
	}

	return QString();
}


QString CFileBasedUndoManagerComp::GetRedoLevelDescription(int stepIndex) const
{
	if ((stepIndex > 0) && (stepIndex <= m_redoList.size())){
		return m_redoList[m_redoList.size() - stepIndex]->description;
	}

	return QString();
}


// reimplemented (imtdoc::IPersistentUndoManager)

void CFileBasedUndoManagerComp::InitializeDocumentContext(const QByteArray& documentId, const QByteArray& documentTypeId)
{
	Q_ASSERT(!m_isInitialized);
	if (m_isInitialized){
		return;
	}

	m_isInitialized = true;

	m_documentId = documentId;
	m_documentTypeId = documentTypeId;

	if (m_undoManagerFilePathCompPtr.IsValid()){
		QString computedFilePath = GetUndoManagerFilePath();
		if (!computedFilePath.isEmpty()){
			m_undoManagerFilePathCompPtr->SetPath(computedFilePath);
		}
	}

	if (m_undoManagerPersistenceCompPtr.IsValid()){
		const QString filePath = GetUndoManagerFilePath();
		if (!filePath.isEmpty()){
			if (m_undoManagerPersistenceCompPtr->LoadFromFile(*this, filePath) != ifile::IFilePersistence::OS_OK){
				SendWarningMessage(0, QObject::tr("Failed to load undo manager state from file: ") + filePath);
			}

			m_modelObserver.RegisterObject(this, &CFileBasedUndoManagerComp::OnUndoManagerStateChanged);
		}
	}

	RemoveOrphanStepFiles();
}


void CFileBasedUndoManagerComp::ResetHistory()
{
	istd::CChangeNotifier notifier(this);
	Q_UNUSED(notifier);

	// the steps are released before the current state is written: a step in the undo list can hold the
	// current state file, and releasing it after the write would remove the new file
	m_beginStatePtr.reset();
	m_beginData.clear();
	m_undoList.clear();
	m_redoList.clear();
	m_documentStatePtr.reset();

	UpdateDocumentState();
}


bool CFileBasedUndoManagerComp::RemoveAllDocumentContexts()
{
	if (!m_rootFolderCompPtr.IsValid()){
		return true;
	}

	const QString rootFolderPath = m_rootFolderCompPtr->GetPath();
	if (rootFolderPath.isEmpty()){
		return true;
	}

	QDir rootDirectory(rootFolderPath);
	if (!rootDirectory.exists()){
		return true;
	}

	// Document data is stored in subdirectories only, files in the root folder are kept
	bool retVal = true;
	const QStringList directoryNames = rootDirectory.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden);
	for (const QString& directoryName : directoryNames){
		QDir documentDirectory(rootDirectory.filePath(directoryName));
		if (!documentDirectory.removeRecursively()){
			SendWarningMessage(0, QObject::tr("Failed to remove undo data directory: ") + documentDirectory.absolutePath());

			retVal = false;
		}
	}

	return retVal;
}


void CFileBasedUndoManagerComp::ResetUndo()
{
	istd::CChangeNotifier notifier(this);
	Q_UNUSED(notifier);

	m_undoList.clear();
	m_redoList.clear();
	m_beginStatePtr.reset();
	m_beginData.clear();
	m_documentStatePtr.reset();
}


bool CFileBasedUndoManagerComp::DoUndo(int steps)
{
	return DoListShift(steps, m_undoList, m_redoList);
}


bool CFileBasedUndoManagerComp::DoRedo(int steps)
{
	return DoListShift(steps, m_redoList, m_undoList);
}


// reimplemented (imod::IObserver)

bool CFileBasedUndoManagerComp::OnModelAttached(imod::IModel* modelPtr, istd::IChangeable::ChangeSet& changeMask)
{
	if (BaseClass2::OnModelAttached(modelPtr, changeMask)){
		// the attached document is not loaded from the current state of a history loaded before it was attached; the
		// step is held until the stored state is restored, as it can be the step holding the stored state
		const UndoStepPtr loadedStatePtr = m_documentStatePtr;

		m_beginStatePtr.reset();
		m_beginData.clear();
		m_isBeginStateStored = false;
		m_documentStatePtr.reset();
		m_documentData.clear();

		if (m_isStoredStatePending){
			RestoreStoredDocumentState();
		}
		else{
			m_storedStateStepPtr.reset();
		}

		return true;
	}

	return false;
}


bool CFileBasedUndoManagerComp::OnModelDetached(imod::IModel* modelPtr)
{
	if (BaseClass2::OnModelDetached(modelPtr)){
		// the snapshots belong to the detached document
		m_beginData.clear();
		m_isBeginStateStored = false;
		m_documentData.clear();

		return true;
	}

	return false;
}


// reimplemented (iser::ISerializable)

bool CFileBasedUndoManagerComp::Serialize(iser::IArchive& archive)
{
	istd::CChangeNotifier notifier(!archive.IsStoring() ? this : nullptr);
	Q_UNUSED(notifier);

	if (m_isDestroying){
		return true;
	}

	static iser::CArchiveTag undoStepsTag("UndoSteps", "List of stored undo steps", iser::CArchiveTag::TT_MULTIPLE);
	static iser::CArchiveTag undoStepTag("UndoStep", "Single undo step", iser::CArchiveTag::TT_GROUP, &undoStepsTag);
	static iser::CArchiveTag redoStepsTag("RedoSteps", "List of stored redo steps", iser::CArchiveTag::TT_MULTIPLE);
	static iser::CArchiveTag redoStepTag("RedoStep", "Single redo step", iser::CArchiveTag::TT_GROUP, &redoStepsTag);
	static iser::CArchiveTag hasCurrentStateTag("HasCurrentState", "Flag indicating whether the current observed document state is stored", iser::CArchiveTag::TT_LEAF);
	static iser::CArchiveTag currentStateTag("CurrentState", "Stored current observed document state", iser::CArchiveTag::TT_GROUP);
	static iser::CArchiveTag storedStateTag("StoredState", "Path to the step file holding the state stored by StoreDocumentState, empty if no file holds it", iser::CArchiveTag::TT_LEAF);

	if (archive.IsStoring()){
		UpdateDocumentState();

		// the document at its stored state, e.g. as it was opened, takes the step written for it here
		if (IsStoredStateWithoutStep()){
			m_storedStateStepPtr = m_documentStatePtr;
		}
	}
	else{
		m_undoList.clear();
		m_redoList.clear();
		m_documentStatePtr.reset();
		m_documentData.clear();
	}

	bool retVal = true;
	retVal = retVal && SerializeUndoList(archive, m_undoList, undoStepsTag, undoStepTag);
	retVal = retVal && SerializeUndoList(archive, m_redoList, redoStepsTag, redoStepTag);

	// the current state is the file holding the document
	bool hasCurrentState = m_documentStatePtr != nullptr;
	retVal = retVal && archive.TagAndProcess(hasCurrentStateTag, hasCurrentState);
	if (retVal && hasCurrentState){
		if (!archive.IsStoring()){
			m_documentStatePtr.reset(new UndoStep);
		}

		retVal = retVal && archive.BeginTag(currentStateTag);
		retVal = retVal && m_documentStatePtr->Serialize(archive);
		retVal = retVal && archive.EndTag(currentStateTag);
	}

	// the stored state comes last: a history written before it was kept ends here and still loads, and the document then
	// keeps the state stored when it was opened
	const UndoStepPtr storedStateStepPtr = m_storedStateStepPtr.lock();
	QString storedStateFilePath = storedStateStepPtr ? storedStateStepPtr->GetFilePath() : QString();
	const bool isStoredStateProcessed = retVal && archive.TagAndProcess(storedStateTag, storedStateFilePath);
	if (archive.IsStoring()){
		retVal = isStoredStateProcessed;
	}

	// the step of the loaded current state is held until the stored state is restored, as it can hold the stored state
	const UndoStepPtr loadedStatePtr = archive.IsStoring() ? UndoStepPtr() : m_documentStatePtr;
	if (retVal && !archive.IsStoring()){
		UpdateNextStepNumber();

		// the document is loaded from the file of the current state; without a document the step is kept as the file
		// of the current state until a document is attached
		if (loadedStatePtr && (GetObservedObject() != NULL)){
			m_documentStatePtr.reset();
			RestoreObservedObject(loadedStatePtr);
		}
	}

	// the stored state is restored in the comparator only while a document is observed, otherwise when one is attached
	if (isStoredStateProcessed && !archive.IsStoring() && !storedStateFilePath.isEmpty()){
		m_storedStateStepPtr = FindStep(storedStateFilePath);

		if (GetObservedObject() != NULL){
			RestoreStoredDocumentState();
		}
		else{
			m_isStoredStatePending = true;
		}
	}

	if (!archive.IsStoring() && !retVal){
		m_storedStateStepPtr.reset();
		m_isStoredStatePending = false;

		SetStepFileAutoRemoveEnabled(false);
		RemoveStoredStepsFromDisk();

		m_undoList.clear();
		m_redoList.clear();
		m_beginStatePtr.reset();
		m_beginData.clear();
		m_documentStatePtr.reset();
	}

	return retVal;
}


// protected methods

bool CFileBasedUndoManagerComp::SerializeUndoList(
			iser::IArchive& archive,
			UndoList& undoList,
			const iser::CArchiveTag& listTag,
			const iser::CArchiveTag& stepTag) const
{
	bool retVal = true;
	int undoStepsCount = undoList.size();

	retVal = retVal && archive.BeginMultiTag(listTag, stepTag, undoStepsCount);
	if (retVal && !archive.IsStoring()){
		undoList.resize(undoStepsCount);
		for (int i = 0; i < undoStepsCount; i++){
			undoList[i].reset(new UndoStep);
		}
	}

	for (int i = 0; i < undoStepsCount; ++i){
		retVal = retVal && archive.BeginTag(stepTag);
		retVal = retVal && undoList[i]->Serialize(archive);
		retVal = retVal && archive.EndTag(stepTag);
	}
	retVal = retVal && archive.EndTag(listTag);

	return retVal;
}


void CFileBasedUndoManagerComp::RemoveStoredStepsFromDisk() const
{
	const QString storageDirectoryPath = GetStorageDirectoryPath();
	if (storageDirectoryPath.isEmpty()){
		return;
	}

	QDir directory(storageDirectoryPath);
	if (!directory.exists()){
		return;
	}

	const QStringList fileNames = directory.entryList(QDir::Files | QDir::NoDotAndDotDot);
	for (const QString& fileName : fileNames){
		// Undo_<n>, Redo_<n> and CurrentState are the names of step files written before the step numbers
		if (		fileName.startsWith(QStringLiteral("Step_")) ||
					fileName.startsWith(QStringLiteral("Undo_")) ||
					fileName.startsWith(QStringLiteral("Redo_")) ||
					fileName.startsWith(QStringLiteral("CurrentState"))){
			QFile::remove(directory.filePath(fileName));
		}
	}
}


void CFileBasedUndoManagerComp::SetStepFileAutoRemoveEnabled(bool value)
{
	for (const UndoStepPtr& stepPtr : m_undoList){
		if (stepPtr){
			stepPtr->SetAutoRemoveOnDestroy(value);
		}
	}

	for (const UndoStepPtr& stepPtr : m_redoList){
		if (stepPtr){
			stepPtr->SetAutoRemoveOnDestroy(value);
		}
	}

	if (m_beginStatePtr){
		m_beginStatePtr->SetAutoRemoveOnDestroy(value);
	}

	if (m_documentStatePtr){
		m_documentStatePtr->SetAutoRemoveOnDestroy(value);
	}
}


bool CFileBasedUndoManagerComp::DoListShift(int steps, UndoList& fromList, UndoList& toList)
{
	bool retVal = false;

	if ((steps > 0) && (fromList.size() >= steps)){
		istd::CChangeNotifier notifier(this);
		Q_UNUSED(notifier);

		iser::ISerializable* objectPtr = GetObservedObject();

		if (objectPtr != NULL){
			Q_ASSERT(!m_isBlocked);
			m_isBlocked = true;

			istd::CChangeNotifier objectNotifier(objectPtr, &s_undoChangeSet);
			Q_UNUSED(objectNotifier);

			// the file that holds the document as it is now goes onto the target list; only when no file holds the
			// document is one written from its snapshot
			UndoStepPtr currentStatePtr = m_documentStatePtr ? m_documentStatePtr : UndoStepPtr(CreateStep(GetDocumentData()));
			if (currentStatePtr){
				toList.push_back(currentStatePtr);
			}

			const UndoStepPtr& sourceStatePtr = fromList[fromList.size() - steps];
			Q_ASSERT(sourceStatePtr);

			UndoStepPtr restoredStatePtr;
			QByteArray restoredData;
			if (RestoreObject(*sourceStatePtr, *objectPtr, restoredData)){
				restoredStatePtr = sourceStatePtr;

				// SHUFFLE: the steps newer than the restored one move to the target list, newest first, and the
				// restored step leaves the source list. Undo 2 at n = 7: the document as it is (n = 7) went onto the
				// redo list above, n = 6 follows it here, and n = 5 is restored, leaving 5 undo and 2 redo steps.
				for (int i = 1; i < steps; ++i){
					toList.push_back(fromList.back());
					fromList.pop_back();
				}

				fromList.pop_back();

				retVal = true;
			}

			objectNotifier.Reset();

			m_isBlocked = false;

			// the document is loaded from this file, so the file and its bytes hold the document as it is now
			m_documentStatePtr = restoredStatePtr;
			m_documentData = restoredData;
		}
	}

	return retVal;
}


CFileBasedUndoManagerComp::UndoStep* CFileBasedUndoManagerComp::CreateStep(const QByteArray& data)
{
	if (data.isEmpty()){
		return NULL;
	}

	const QString filePath = CreateStepFilePath();
	if (filePath.isEmpty()){
		return NULL;
	}

	// the snapshot is written as it is: the document is not serialized again
	QFile file(filePath);
	if (!file.open(QIODevice::WriteOnly) || (file.write(data) != data.size()) || !file.flush()){
		file.remove();

		return NULL;
	}

	return new UndoStep(filePath);
}


bool CFileBasedUndoManagerComp::RestoreObject(const UndoStep& state, iser::ISerializable& object, QByteArray& data)
{
	data.clear();

	const QByteArray fileData = state.ReadData();
	if (fileData.isEmpty() || !LoadObject(fileData, object)){
		return false;
	}

	data = fileData;

	return true;
}


bool CFileBasedUndoManagerComp::LoadObject(const QByteArray& data, iser::ISerializable& object) const
{
	iser::CMemoryReadArchive archive(data.constData(), int(data.size()));

	return archive.IsValid() && object.Serialize(archive);
}


const QByteArray& CFileBasedUndoManagerComp::GetDocumentData() const
{
	iser::ISerializable* objectPtr = GetObservedObject();
	if (m_documentData.isEmpty() && (objectPtr != NULL)){
		CSnapshotArchive archive(GetVersionInfo());
		if (objectPtr->Serialize(archive)){
			m_documentData = archive.GetData();
		}
	}

	return m_documentData;
}


void CFileBasedUndoManagerComp::UpdateDocumentState()
{
	if (GetObservedObject() == NULL){
		m_documentStatePtr.reset();
	}
	else if (!m_documentStatePtr){
		m_documentStatePtr.reset(CreateStep(GetDocumentData()));
	}
}


void CFileBasedUndoManagerComp::RestoreObservedObject(const UndoStepPtr& statePtr)
{
	iser::ISerializable* objectPtr = GetObservedObject();
	if (objectPtr == NULL){
		return;
	}

	Q_ASSERT(!m_isBlocked);
	m_isBlocked = true;

	istd::CChangeNotifier objectNotifier(objectPtr, &s_undoChangeSet);
	Q_UNUSED(objectNotifier);

	QByteArray data;
	const bool isRestored = RestoreObject(*statePtr, *objectPtr, data);

	objectNotifier.Reset();

	m_isBlocked = false;

	if (isRestored){
		// the document is loaded from this file, so the file and its bytes hold the document as it is now
		m_documentStatePtr = statePtr;
		m_documentData = data;
	}
}


CFileBasedUndoManagerComp::UndoStepPtr CFileBasedUndoManagerComp::FindStep(const QString& filePath) const
{
	for (const UndoStepPtr& stepPtr : m_undoList + m_redoList + UndoList{m_documentStatePtr}){
		if (stepPtr && (stepPtr->GetFilePath() == filePath)){
			return stepPtr;
		}
	}

	return UndoStepPtr();
}


void CFileBasedUndoManagerComp::RestoreStoredDocumentState()
{
	m_isStoredStatePending = false;

	const UndoStepPtr stepPtr = m_storedStateStepPtr.lock();
	if (!stepPtr || (GetObservedObject() == NULL)){
		return;
	}

	// the snapshot of the document is known when the document was loaded from this step
	const QByteArray data = (stepPtr == m_documentStatePtr) ? GetDocumentData() : stepPtr->ReadData();
	if (data.isEmpty()){
		// the document keeps the state stored when it was opened
		SendWarningMessage(0, QObject::tr("Failed to load the stored document state from file: ") + stepPtr->GetFilePath());

		m_storedStateStepPtr.reset();

		return;
	}

	// a snapshot of other versions never compares equal to the document: it keeps the state stored when it was opened
	if (!IsCurrentVersionSnapshot(data)){
		m_storedStateStepPtr.reset();

		return;
	}

	SetStoredDocumentState(data);
}


bool CFileBasedUndoManagerComp::IsCurrentVersionSnapshot(const QByteArray& data) const
{
	// a snapshot starts with the archive header, which holds the version information it was written with
	const iser::CMemoryWriteArchive headerArchive(GetVersionInfo());
	const QByteArray header(static_cast<const char*>(headerArchive.GetBuffer()), headerArchive.GetBufferSize());

	return data.startsWith(header);
}


bool CFileBasedUndoManagerComp::IsStoredStateWithoutStep() const
{
	return m_storedStateStepPtr.expired() && HasStoredDocumentState() && (GetDocumentChangeFlag() == DCF_EQUAL);
}


QString CFileBasedUndoManagerComp::CreateStepFilePath()
{
	QString storageDirectoryPath = GetStorageDirectoryPath();
	if (storageDirectoryPath.isEmpty()){
		return QString();
	}

	QDir directory(storageDirectoryPath);
	if (!directory.exists()){
		if (!directory.mkpath(".")){
			return QString();
		}
	}

	// a file of the number can only exist if it is not a step file of this history, e.g. written by another process
	QString filePath;
	do{
		filePath = directory.filePath(QString("Step_%1.%2").arg(m_nextStepNumber++).arg(s_snapshotFileExtension));
	} while (QFile::exists(filePath));

	return filePath;
}


void CFileBasedUndoManagerComp::UpdateNextStepNumber()
{
	int maxStepNumber = -1;
	for (const UndoStepPtr& stepPtr : m_undoList + m_redoList + UndoList{m_documentStatePtr}){
		if (stepPtr){
			maxStepNumber = qMax(maxStepNumber, GetStepNumber(stepPtr->GetFilePath()));
		}
	}

	m_nextStepNumber = maxStepNumber + 1;
}


void CFileBasedUndoManagerComp::RemoveOrphanStepFiles() const
{
	const QString storageDirectoryPath = GetStorageDirectoryPath();
	if (storageDirectoryPath.isEmpty()){
		return;
	}

	QSet<QString> stepFilePaths;
	for (const UndoStepPtr& stepPtr : m_undoList + m_redoList + UndoList{m_beginStatePtr, m_documentStatePtr}){
		if (stepPtr){
			stepFilePaths.insert(QFileInfo(stepPtr->GetFilePath()).absoluteFilePath());
		}
	}

	QDir directory(storageDirectoryPath);
	const QStringList fileNames = directory.entryList(QStringList() << QStringLiteral("*.") + s_snapshotFileExtension, QDir::Files);
	for (const QString& fileName : fileNames){
		const QString filePath = QFileInfo(directory.filePath(fileName)).absoluteFilePath();
		if (!stepFilePaths.contains(filePath)){
			QFile::remove(filePath);
		}
	}
}


int CFileBasedUndoManagerComp::GetStepNumber(const QString& filePath)
{
	static const QString stepFilePrefix = QStringLiteral("Step_");

	const QString baseName = QFileInfo(filePath).completeBaseName();
	if (!baseName.startsWith(stepFilePrefix)){
		return -1;
	}

	bool isNumber = false;
	const int stepNumber = baseName.mid(stepFilePrefix.size()).toInt(&isNumber);

	return isNumber ? stepNumber : -1;
}


QString CFileBasedUndoManagerComp::GetStorageDirectoryPath() const
{
	if (!m_rootFolderCompPtr.IsValid() || m_documentId.isEmpty()){
		return QString();
	}

	QDir directory(m_rootFolderCompPtr->GetPath());

	if (!m_documentTypeId.isEmpty()){
		return directory.filePath(QString::fromUtf8(m_documentTypeId) + "/" + QString::fromUtf8(m_documentId));
	}

	return directory.filePath(QString::fromUtf8(m_documentId));
}


QString CFileBasedUndoManagerComp::GetPersistenceFileExtension(ifile::IFilePersistence* persistencePtr) const
{
	if (persistencePtr == NULL){
		return QString();
	}

	QStringList extensions;
	if (!persistencePtr->GetFileExtensions(extensions, nullptr, ifile::IFileTypeInfo::QF_SAVE | ifile::IFileTypeInfo::QF_FILE, false)){
		return QString();
	}

	if (extensions.isEmpty()){
		return QString();
	}

	QString extension = extensions.first().trimmed();
	while (extension.startsWith('*') || extension.startsWith('.')){
		extension.remove(0, 1);
	}

	return extension;
}


QString CFileBasedUndoManagerComp::GetUndoManagerFilePath() const
{
	QString storageDirectoryPath = GetStorageDirectoryPath();
	if (storageDirectoryPath.isEmpty()){
		return QString();
	}

	QDir storageDirectory(storageDirectoryPath);

	QString undoManagerFileName = "UndoManager";
	QString extension = GetPersistenceFileExtension(m_undoManagerPersistenceCompPtr.GetPtr());
	if (!extension.isEmpty()){
		undoManagerFileName += "." + extension;
	}

	return storageDirectory.filePath(undoManagerFileName);
}


void CFileBasedUndoManagerComp::OnUndoManagerStateChanged(
			const istd::IChangeable::ChangeSet& /*changeSet*/,
			const istd::IChangeable* /*objectPtr*/)
{
	if (!m_undoManagerPersistenceCompPtr.IsValid()){
		return;
	}

	const QString filePath = GetUndoManagerFilePath();
	if (!filePath.isEmpty()){
		m_undoManagerPersistenceCompPtr->SaveToFile(*this, filePath);
	}
}


// reimplemented (idoc::IDocumentStateComparator)

bool CFileBasedUndoManagerComp::StoreDocumentState()
{
	// the stored state is held by the step that holds the document, if one does; otherwise the step written for the
	// document at its stored state with the next recorded change or history save is taken
	m_storedStateStepPtr = m_documentStatePtr;

	const bool retVal = BaseClass2::StoreDocumentState();

	// the comparator serialized the document as a snapshot, so it is not serialized again for the next change
	if (retVal && m_documentData.isEmpty()){
		m_documentData = GetStoredDocumentState();
	}

	return retVal;
}


bool CFileBasedUndoManagerComp::RestoreDocumentState()
{
	return false;
}


// reimplemented (imod::TSingleModelObserverBase<iser::ISerializable>)

iser::ISerializable* CFileBasedUndoManagerComp::CastFromModel(imod::IModel* modelPtr) const
{
	return CompCastPtr<iser::ISerializable>(modelPtr);
}


// reimplemented (imod::IObserver)

void CFileBasedUndoManagerComp::BeforeUpdate(imod::IModel* modelPtr)
{
	BaseClass2::BeforeUpdate(modelPtr);

	if (m_isDestroying){
		return;
	}

	if (!m_isBlocked && m_beginData.isEmpty() && modelPtr != nullptr){
		// the snapshot of the document as it is now is the snapshot before this change; a file of it is written only
		// if the change is recorded
		m_beginData = GetDocumentData();
		m_beginStatePtr = m_documentStatePtr;
		m_isBeginStateStored = IsStoredStateWithoutStep();
	}
}


void CFileBasedUndoManagerComp::AfterUpdate(imod::IModel* modelPtr, const istd::IChangeable::ChangeSet& changeSet)
{
	if (m_isDestroying){
		BaseClass2::AfterUpdate(modelPtr, changeSet);
		return;
	}

	Q_ASSERT(!changeSet.IsEmpty());

	istd::CChangeGroup changeGroup(this);

	// neither the snapshot nor a file of the changed document is known until the snapshot after the change is taken
	m_documentData.clear();
	m_documentStatePtr.reset();

	bool skipUndo = changeSet.ContainsExplicit(istd::IChangeable::CF_NO_UNDO, true);

	if (!m_isBlocked && !skipUndo && !m_beginData.isEmpty()){
		const QByteArray& data = GetDocumentData();
		if (data.isEmpty()){
			qDebug("Undo Manager: Object serialization failed");
		}
		else if (data == m_beginData){
			// the change left the document as it was: the snapshot and the file before the change still hold it
			m_documentData = m_beginData;
			m_documentStatePtr = m_beginStatePtr;
		}
		else{
			UndoStepPtr beginStatePtr = m_beginStatePtr ? m_beginStatePtr : UndoStepPtr(CreateStep(m_beginData));
			if (beginStatePtr){
				istd::CChangeNotifier notifier(this);
				Q_UNUSED(notifier);

				m_undoList.push_back(beginStatePtr);
				m_undoList.back()->description = changeSet.GetDescription();

				m_redoList.clear();
			}

			// the stored state without a file, e.g. the document as it was opened, takes the file written for it here
			if (m_isBeginStateStored){
				m_storedStateStepPtr = beginStatePtr;
			}

			// the history save and the next change use this file
			m_documentStatePtr.reset(CreateStep(data));
		}

		m_beginStatePtr.reset();
		m_beginData.clear();
		m_isBeginStateStored = false;
	}

	BaseClass2::AfterUpdate(modelPtr, changeSet);
}


// reimplemented (icomp::CComponentBase)

void CFileBasedUndoManagerComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	m_versionInfoCompPtr.EnsureInitialized();

	SetVersionInfo(m_versionInfoCompPtr.GetPtr());
}


void CFileBasedUndoManagerComp::OnComponentDestroyed()
{
	m_isDestroying = true;
	m_modelObserver.UnregisterAllObjects();

	EnsureModelDetached();
	SetStepFileAutoRemoveEnabled(false);

	SetVersionInfo(NULL);

	BaseClass::OnComponentDestroyed();
}


// public methods of embedded class UndoStep

CFileBasedUndoManagerComp::UndoStep::UndoStep(const QString& filePath)
	: filePath(filePath)
{}


CFileBasedUndoManagerComp::UndoStep::~UndoStep()
{
	if (autoRemoveOnDestroy && !filePath.isEmpty() && QFile::exists(filePath)){
		QFile::remove(filePath);
	}
}


const QString& CFileBasedUndoManagerComp::UndoStep::GetFilePath() const
{
	return filePath;
}


void CFileBasedUndoManagerComp::UndoStep::SetAutoRemoveOnDestroy(bool value)
{
	autoRemoveOnDestroy = value;
}


QByteArray CFileBasedUndoManagerComp::UndoStep::ReadData() const
{
	QFile file(filePath);

	return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}


// reimplemented (iser::ISerializable)

bool CFileBasedUndoManagerComp::UndoStep::Serialize(iser::IArchive& archive)
{
	static iser::CArchiveTag filePathTag("FilePath", "Path to the file storing the document state", iser::CArchiveTag::TT_LEAF);
	static iser::CArchiveTag descriptionTag("Description", "Description of the undo step", iser::CArchiveTag::TT_LEAF);

	bool retVal = archive.TagAndProcess(filePathTag, filePath);
	retVal = retVal && archive.TagAndProcess(descriptionTag, description);

	// a step file written before the snapshot format holds no snapshot, so the history it belongs to is not loaded
	if (retVal && !archive.IsStoring()){
		retVal = (QFileInfo(filePath).suffix() == s_snapshotFileExtension);
	}

	return retVal;
}


} // namespace imtdoc
