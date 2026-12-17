// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdoc/CFileBasedUndoManagerComp.h>


// Qt includes
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>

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
:m_uniqueFileCounter(0),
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
	m_currentStatePtr.reset();
	m_documentStatePtr.reset();

	UpdateDocumentState();
	m_currentStatePtr = m_documentStatePtr;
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
	m_currentStatePtr.reset();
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
		m_beginStatePtr.reset();
		m_beginData.clear();
		m_currentStatePtr.reset();
		m_documentStatePtr.reset();
		m_documentData.clear();
		m_storedStatePtr.reset();
		m_storedStateData.clear();

		return true;
	}

	return false;
}


bool CFileBasedUndoManagerComp::OnModelDetached(imod::IModel* modelPtr)
{
	if (BaseClass2::OnModelDetached(modelPtr)){
		// the snapshots belong to the detached document
		m_beginData.clear();
		m_documentData.clear();
		m_storedStateData.clear();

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
		m_currentStatePtr = m_documentStatePtr;
	}
	else{
		m_undoList.clear();
		m_redoList.clear();
	}

	bool retVal = true;
	retVal = retVal && SerializeUndoList(archive, m_undoList, undoStepsTag, undoStepTag);
	retVal = retVal && SerializeUndoList(archive, m_redoList, redoStepsTag, redoStepTag);

	bool hasCurrentState = m_currentStatePtr != nullptr;
	retVal = retVal && archive.TagAndProcess(hasCurrentStateTag, hasCurrentState);
	if (retVal && hasCurrentState){
		if (!archive.IsStoring()){
			m_currentStatePtr.reset(new UndoStep);
		}

		retVal = retVal && archive.BeginTag(currentStateTag);
		retVal = retVal && m_currentStatePtr->Serialize(archive);
		retVal = retVal && archive.EndTag(currentStateTag);
	}

	// the stored state comes last: a history written before it was kept ends here and still loads, and the document then
	// keeps the state stored when it was opened
	QString storedStateFilePath = m_storedStatePtr ? m_storedStatePtr->GetFilePath() : QString();
	const bool isStoredStateProcessed = retVal && archive.TagAndProcess(storedStateTag, storedStateFilePath);
	if (archive.IsStoring()){
		retVal = isStoredStateProcessed;
	}

	if (retVal && !archive.IsStoring() && m_currentStatePtr){
		RestoreObservedObject(m_currentStatePtr);
	}

	if (isStoredStateProcessed && !archive.IsStoring() && !storedStateFilePath.isEmpty()){
		LoadStoredState(storedStateFilePath);
	}

	if (!archive.IsStoring() && !retVal){
		SetStepFileAutoRemoveEnabled(false);
		RemoveStoredStepsFromDisk();

		m_undoList.clear();
		m_redoList.clear();
		m_beginStatePtr.reset();
		m_beginData.clear();
		m_currentStatePtr.reset();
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
		if (fileName.startsWith(QStringLiteral("Undo_")) || fileName.startsWith(QStringLiteral("Redo_")) || fileName.startsWith(QStringLiteral("CurrentState"))){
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

	if (m_currentStatePtr){
		m_currentStatePtr->SetAutoRemoveOnDestroy(value);
	}

	if (m_storedStatePtr){
		m_storedStatePtr->SetAutoRemoveOnDestroy(value);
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

			// FILE NAMES: a step file is never renamed. The file that holds the document as it is now goes onto the
			// target list under the name it was written with. Only when no file holds the document is one written
			// from its snapshot, and only that new file is named after the target list (Redo_<n> on undo, Undo_<n>
			// on redo). The list that holds a step tells whether it is an undo or a redo step; its file name does not.
			QString targetPrefix = (&toList == &m_undoList) ? "Undo_" : "Redo_";
			QString targetFileName = QString("%1%2").arg(targetPrefix).arg(toList.size());
			UndoStepPtr currentStatePtr = m_documentStatePtr ? m_documentStatePtr : UndoStepPtr(CreateStep(GetDocumentData(), targetFileName));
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


CFileBasedUndoManagerComp::UndoStep* CFileBasedUndoManagerComp::CreateStep(const QByteArray& data, const QString& stepFileName)
{
	if (data.isEmpty()){
		return NULL;
	}

	QString filePath = CreateStepFilePath(stepFileName);
	if (filePath.isEmpty()){
		return NULL;
	}

	QDir directory(GetStorageDirectoryPath());
	while (QFile::exists(filePath)){
		filePath = directory.filePath(QString("%1_%2.%3").arg(stepFileName).arg(m_uniqueFileCounter++).arg(s_snapshotFileExtension));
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

	// a step file written before the snapshot format holds no snapshot: it is read by the document persistence
	const QByteArray fileData = state.ReadData();
	if (fileData.isEmpty()){
		return m_documentPersistenceCompPtr.IsValid()
					&& (m_documentPersistenceCompPtr->LoadFromFile(object, state.GetFilePath()) == ifile::IFilePersistence::OS_OK);
	}

	if (!LoadObject(fileData, object)){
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
		m_documentStatePtr.reset(CreateStep(GetDocumentData(), "CurrentState"));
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


void CFileBasedUndoManagerComp::LoadStoredState(const QString& filePath)
{
	// a file has one owner, which removes it: the stored state shares the step of the history that holds its file
	UndoStepPtr statePtr;
	for (const UndoStepPtr& stepPtr : m_undoList + m_redoList + UndoList{m_currentStatePtr}){
		if (stepPtr && (stepPtr->GetFilePath() == filePath)){
			statePtr = stepPtr;
		}
	}

	if (!statePtr){
		statePtr.reset(new UndoStep(filePath));
	}

	// the bytes of the file the document was loaded from are known; a file written before the snapshot format holds none,
	// and the document then keeps the state stored when it was opened
	const QByteArray data = (statePtr == m_documentStatePtr) ? m_documentData : statePtr->ReadData();
	if (!data.isEmpty()){
		m_storedStatePtr = statePtr;
		m_storedStateData = data;
	}
}


QString CFileBasedUndoManagerComp::CreateStepFilePath(const QString& stepFileName) const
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

	return directory.filePath(stepFileName + "." + s_snapshotFileExtension);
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

bool CFileBasedUndoManagerComp::HasStoredDocumentState() const
{
	return !m_storedStateData.isEmpty();
}


bool CFileBasedUndoManagerComp::StoreDocumentState()
{
	istd::CChangeNotifier notifier(this);
	Q_UNUSED(notifier);

	// the stored state shares the snapshot of the document and the step file that holds it, so the history keeps the step
	// the document was stored at; before the document context is initialized no file can be written, and the file of the
	// next recorded change is taken instead
	m_storedStateData = GetDocumentData();
	UpdateDocumentState();
	m_storedStatePtr = m_documentStatePtr;

	return !m_storedStateData.isEmpty();
}


bool CFileBasedUndoManagerComp::RestoreDocumentState()
{
	iser::ISerializable* objectPtr = GetObservedObject();
	if (m_storedStateData.isEmpty() || (objectPtr == NULL)){
		return false;
	}

	istd::CChangeNotifier notifier(this);
	Q_UNUSED(notifier);

	Q_ASSERT(!m_isBlocked);
	m_isBlocked = true;
	const bool retVal = LoadObject(m_storedStateData, *objectPtr);
	m_isBlocked = false;

	// no step file holds the document loaded from the stored state
	m_documentStatePtr.reset();

	if (retVal){
		m_documentData = m_storedStateData;
	}
	else{
		m_documentData.clear();
		m_undoList.clear();
		m_redoList.clear();
	}

	return retVal;
}


idoc::IDocumentStateComparator::DocumentChangeFlag CFileBasedUndoManagerComp::GetDocumentChangeFlag() const
{
	if (m_storedStateData.isEmpty()){
		return DCF_UNKNOWN;
	}

	const QByteArray& data = GetDocumentData();
	if (data.isEmpty()){
		return DCF_UNKNOWN;
	}

	return (data == m_storedStateData) ? DCF_EQUAL : DCF_DIFFERENT;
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
			UndoStepPtr beginStatePtr = m_beginStatePtr ? m_beginStatePtr : UndoStepPtr(CreateStep(m_beginData, QString("Undo_%1").arg(m_undoList.size())));
			if (beginStatePtr){
				istd::CChangeNotifier notifier(this);
				Q_UNUSED(notifier);

				m_undoList.push_back(beginStatePtr);
				m_undoList.back()->description = changeSet.GetDescription();

				m_redoList.clear();
			}

			// the stored state without a file, e.g. the document as it was opened, takes the file written for it here
			if (!m_storedStatePtr && (m_beginData == m_storedStateData)){
				m_storedStatePtr = beginStatePtr;
			}

			// the history save and the next change use this file, named after the step it takes with the next change
			m_documentStatePtr.reset(CreateStep(data, QString("Undo_%1").arg(m_undoList.size())));
		}

		m_beginStatePtr.reset();
		m_beginData.clear();
	}

	BaseClass2::AfterUpdate(modelPtr, changeSet);
}


// reimplemented (icomp::CComponentBase)

void CFileBasedUndoManagerComp::OnComponentDestroyed()
{
	m_isDestroying = true;
	m_modelObserver.UnregisterAllObjects();

	EnsureModelDetached();
	SetStepFileAutoRemoveEnabled(false);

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
	if (QFileInfo(filePath).suffix() != s_snapshotFileExtension){
		return QByteArray();
	}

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

	return retVal;
}


} // namespace imtdoc
