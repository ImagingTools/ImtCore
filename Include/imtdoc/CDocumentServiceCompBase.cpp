// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdoc/CDocumentServiceCompBase.h>


// Qt includes
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonParseError>
#include <QtCore/QMetaObject>
#include <QtCore/QMutexLocker>
#include <QtCore/QSaveFile>
#include <QtCore/QSet>
#include <QtCore/QString>

// ACF includes
#include <istd/CChangeNotifier.h>
#include <iprm/CIdParam.h>
#include <iprm/CParamsSet.h>

// ImtCore includes
#include <imtdoc/imtdoc.h>


namespace imtdoc
{


static const QString s_documentsKey = QStringLiteral("Documents");
static const QString s_documentIdKey = QStringLiteral("DocumentId");
static const QString s_typeIdKey = QStringLiteral("TypeId");
static const QString s_documentSourceRefKey = QStringLiteral("DocumentSourceRef");
static const QString s_nameKey = QStringLiteral("Name");
static const QString s_isReadOnlyKey = QStringLiteral("IsReadOnly");
// Version 1 had no version key and kept the bare login of a user as the key of its documents
static const QString s_formatVersionKey = QStringLiteral("FormatVersion");
static const int s_formatVersion = 2;
static const QString s_workspacesKey = QStringLiteral("Workspaces");
static const QString s_workspaceIdKey = QStringLiteral("WorkspaceId");
static const QString s_documentIdsKey = QStringLiteral("DocumentIds");
static const QString s_singleDocumentInstanceKey = QStringLiteral("SingleDocumentInstance");
// Optional: the revisions of the source that the unsaved changes of the document are based on
static const QString s_sourceCurrentRevisionKey = QStringLiteral("SourceCurrentRevision");
static const QString s_sourceLastRevisionKey = QStringLiteral("SourceLastRevision");


// protected methods

// reimplemented (icomp::CComponentBase)

void CDocumentServiceCompBase::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	if (!IsStatePersistenceEnabled()){
		return;
	}

	const QString filePath = GetStateFilePath();
	if (filePath.isEmpty()){
		return;
	}

	if (!QFileInfo::exists(filePath)){
		RemovePersistedDocumentData();

		return;
	}

	LoadFromFile(filePath);
}


void CDocumentServiceCompBase::OnComponentDestroyed()
{
	if (IsStatePersistenceEnabled()){
		SaveToFile(GetStateFilePath());
	}

	BaseClass::OnComponentDestroyed();
}


// reimplemented (istd::IChangeable)

void CDocumentServiceCompBase::OnEndChanges(const ChangeSet& changeSet)
{
	if (m_isStateLoading || !IsStatePersistenceEnabled()){
		BaseClass2::OnEndChanges(changeSet);

		return;
	}

	const QString filePath = GetStateFilePath();
	if (!filePath.isEmpty()){
		RequestSaveToFile(filePath);
	}

	BaseClass2::OnEndChanges(changeSet);
}


// reimplemented (imtdoc::CDocumentServiceBase)

QString CDocumentServiceCompBase::GetDefaultDocumentName(const WorkingDocument& document) const
{
	const imtdoc::IDocumentNameProvider* nameProviderPtr = GetDocumentNameProvider(document.typeId);
	if (nameProviderPtr == nullptr){
		return QString();
	}

	const iprm::IParamsSetUniquePtr sourceParamsPtr = CreateDocumentSourceParams(document);

	return nameProviderPtr->GetDefaultDocumentName(*document.objectPtr, sourceParamsPtr.GetPtr());
}


bool CDocumentServiceCompBase::HasDocumentNameProvider(const QByteArray& typeId) const
{
	return GetDocumentNameProvider(typeId) != nullptr;
}


bool CDocumentServiceCompBase::ValidateDocumentData(
			const WorkingDocument& document,
			OperationStatus& status,
			QString* errorMessage,
			const imtbase::IOperationContext* operationContextPtr,
			const QByteArray& languageId) const
{
	status = OS_OK;
	if (errorMessage != nullptr){
		errorMessage->clear();
	}

	if (!document.objectPtr.IsValid()){
		status = OS_INVALID_DOCUMENT_DATA;
		if (errorMessage != nullptr){
			*errorMessage = GetInvalidDocumentMessage();
		}
		return false;
	}

	const imtdoc::IDocumentValidator* documentValidator = GetDocumentValidator(document.typeId);
	if (documentValidator == nullptr){
		return true;
	}

	const iprm::IParamsSetUniquePtr sourceParamsPtr = CreateDocumentSourceParams(document);

	// The source parameters and the language of the caller; a new document has no source parameters
	iprm::CParamsSet validationParams;
	validationParams.SetSlaveSet(sourceParamsPtr.GetPtr());
	if (!languageId.isEmpty()){
		iprm::CIdParam* languageIdParamPtr = new iprm::CIdParam;
		languageIdParamPtr->SetId(languageId);
		validationParams.SetEditableParameter(s_languageIdParamId, languageIdParamPtr, true);
	}

	QString validationMessage;
	if (!documentValidator->ValidateDocumentData(*document.objectPtr, validationMessage, &validationParams, operationContextPtr)){
		status = OS_INVALID_DOCUMENT_DATA;
		if (errorMessage != nullptr){
			*errorMessage = validationMessage.isEmpty() ? GetInvalidDocumentMessage() : validationMessage;
		}
		QString warningMessage = QStringLiteral("Document validation failed for type '%1'")
			.arg(document.typeId);
		if (!validationMessage.isEmpty()){
			warningMessage = QStringLiteral("%1: %2").arg(warningMessage, validationMessage);
			SendWarningMessage(kValidationFailureWarningId, warningMessage);
		}
		else{
			SendWarningMessage(kValidationFailureWithoutMessageWarningId, warningMessage);
		}
		return false;
	}

	return true;
}


QList<imtdoc::IDocumentServiceEventHandler*> CDocumentServiceCompBase::GetDocumentServiceEventHandlers() const
{
	QList<imtdoc::IDocumentServiceEventHandler*> retVal = CDocumentServiceBase::GetDocumentServiceEventHandlers();

	if (m_handlerCompPtr.IsValid()){
		for (int i = 0; i < m_handlerCompPtr.GetCount(); i++){
			if (m_handlerCompPtr[i] != nullptr){
				retVal.append(m_handlerCompPtr[i]);
			}
		}
	}

	return retVal;
}


istd::IChangeableUniquePtr CDocumentServiceCompBase::CreateObject(const QByteArray& typeId) const
{
	int index = GetObjectFactoryIndex(typeId);
	if (index >= 0 && m_objectFactListCompPtr[index] != nullptr){
		return m_objectFactListCompPtr.CreateInstance(index);
	}

	const QByteArray errorMessage = QStringLiteral("Factory not found for the type: '%1'").arg(typeId).toUtf8();
	Q_ASSERT_X(false, "CDocumentServiceCompBase::CreateObject", errorMessage.constData());

	return nullptr;
}


idoc::IUndoManagerUniquePtr CDocumentServiceCompBase::CreateUndoManager() const
{
	idoc::IUndoManagerUniquePtr retVal;

	if (m_persistUndoManagerFactPtr.IsValid()){
		retVal = m_persistUndoManagerFactPtr.CreateInstance();
	}
	
	if (!retVal.IsValid() && m_undoManagerFactPtr.IsValid()){
		retVal = m_undoManagerFactPtr.CreateInstance();
	}

	const QByteArray errorMessage = QStringLiteral("Factory not found").toUtf8();
	Q_ASSERT_X(retVal.IsValid(), "CDocumentServiceCompBase::CreateUndoManager", errorMessage.constData());

	return retVal;
}


bool CDocumentServiceCompBase::IsSingleCopyMode() const
{
	return m_isSingleCopyModeAttrPtr.IsValid() && *m_isSingleCopyModeAttrPtr;
}


// private methods

int CDocumentServiceCompBase::GetObjectFactoryIndex(const QByteArray& typeId) const
{
	int count = qMin(m_objectTypeIdsAttrPtr.GetCount(), m_objectFactListCompPtr.GetCount());
	for (int i = 0; i < count; i++){
		if (m_objectTypeIdsAttrPtr[i] == typeId){
			return i;
		}
	}

	return -1;
}


const imtdoc::IDocumentNameProvider* CDocumentServiceCompBase::GetDocumentNameProvider(const QByteArray& typeId) const
{
	int index = GetObjectFactoryIndex(typeId);
	if ((index >= 0) && (index < m_documentNameProviderCompPtr.GetCount())){
		return m_documentNameProviderCompPtr[index];
	}

	return nullptr;
}


const imtdoc::IDocumentValidator* CDocumentServiceCompBase::GetDocumentValidator(const QByteArray& typeId) const
{
	int index = GetObjectFactoryIndex(typeId);
	if ((index >= 0) && (index < m_documentValidatorCompPtr.GetCount())){
		return m_documentValidatorCompPtr[index];
	}

	return nullptr;
}


bool CDocumentServiceCompBase::OnDocumentCreated(const QByteArray& typeId, const iprm::IParamsSet* initParams, istd::IChangeable& document, QString& errorMessage)
{
	imtdoc::IDocumentInitDelegate* delegatePtr = GetDocumentInitDelegate(typeId);
	if (delegatePtr != nullptr){
		if (!delegatePtr->InitializeDocument(typeId, document, errorMessage, initParams)){
			return false;
		}
		return true;
	}

	if (initParams != nullptr){
		errorMessage = QStringLiteral("Document initialization failed: init parameters provided but no init delegate registered");
		return false;
	}

	return true;
}


imtdoc::IDocumentInitDelegate* CDocumentServiceCompBase::GetDocumentInitDelegate(const QByteArray& typeId) const
{
	int index = GetObjectFactoryIndex(typeId);
	if ((index >= 0) && (index < m_documentInitDelegateCompPtr.GetCount())){
		return m_documentInitDelegateCompPtr[index];
	}

	return nullptr;
}


bool CDocumentServiceCompBase::LoadFromFile(const QString& filePath)
{
	if (filePath.isEmpty()){
		SendErrorMessage(0, QStringLiteral("Document service state file path is empty"));

		return false;
	}

	QFile file(filePath);
	if (!file.open(QIODevice::ReadOnly)){
		SendErrorMessage(0, QStringLiteral("Cannot open document service state file '%1': %2").arg(filePath, file.errorString()));
		RemovePersistedDocumentData();

		return false;
	}

	const QByteArray fileData = file.readAll();
	file.close();

	QJsonParseError parseError;
	const QJsonDocument jsonDocument = QJsonDocument::fromJson(fileData, &parseError);
	if (parseError.error != QJsonParseError::NoError || !jsonDocument.isObject()){
		SendErrorMessage(0, QStringLiteral("Cannot parse document service state file '%1': %2").arg(filePath, parseError.errorString()));
		RemovePersistedDocumentData();

		return false;
	}

	ServiceState state;
	if (!ServiceStateFromJson(jsonDocument.object(), state)){
		SendErrorMessage(0, QStringLiteral("Invalid content or format version of document service state file '%1'").arg(filePath));
		RemovePersistedDocumentData();

		return false;
	}

	// The loaded state must not be written back to the file while it is being restored
	m_isStateLoading = true;
	const bool retVal = RestoreServiceState(state);
	m_isStateLoading = false;

	return retVal;
}


bool CDocumentServiceCompBase::SaveToFile(const QString& filePath) const
{
	if (filePath.isEmpty()){
		SendErrorMessage(0, QStringLiteral("Document service state file path is empty"));

		return false;
	}

	ServiceState state;
	QMutexLocker documentLocker(&m_mutex);
	PrepareServiceState(state);

	QMutexLocker locker(&m_stateFileMutex);
	documentLocker.unlock();

	const QByteArray fileData = QJsonDocument(ServiceStateToJson(state)).toJson(QJsonDocument::Indented);

	const QString directoryPath = QFileInfo(filePath).absolutePath();
	if (!QDir().mkpath(directoryPath)){
		SendErrorMessage(0, QStringLiteral("Cannot create directory '%1' for document service state file").arg(directoryPath));

		return false;
	}

	QSaveFile file(filePath);
	if (!file.open(QIODevice::WriteOnly)){
		SendErrorMessage(0, QStringLiteral("Cannot open document service state file '%1' for writing: %2").arg(filePath, file.errorString()));

		return false;
	}

	if (file.write(fileData) != fileData.size()){
		SendErrorMessage(0, QStringLiteral("Cannot write document service state file '%1': %2").arg(filePath, file.errorString()));
		file.cancelWriting();

		return false;
	}

	if (!file.commit()){
		SendErrorMessage(0, QStringLiteral("Cannot save document service state file '%1': %2").arg(filePath, file.errorString()));

		return false;
	}

	return true;
}


void CDocumentServiceCompBase::PrepareServiceState(ServiceState& state) const
{
	state.documents.clear();
	state.workspaceDocumentIds = m_workspaceDocumentIds;

	for (auto documentIt = m_documents.constBegin(); documentIt != m_documents.constEnd(); ++documentIt){
		const WorkingDocument& workingDocument = documentIt.value();

		DocumentInfo documentInfo;
		documentInfo.documentId = documentIt.key();
		documentInfo.typeId = workingDocument.typeId;
		documentInfo.documentSourceRef = workingDocument.documentSourceRef;
		documentInfo.name = workingDocument.name;
		documentInfo.isReadOnly = workingDocument.isReadOnly;
		documentInfo.singleDocumentInstance = workingDocument.singleDocumentInstance;
		documentInfo.sourceRevision = workingDocument.sourceRevision;

		state.documents.insert(documentInfo.documentId, documentInfo);
	}
}


QJsonObject CDocumentServiceCompBase::ServiceStateToJson(const ServiceState& state)
{
	QJsonArray documentsArray;
	for (const DocumentInfo& documentInfo : state.documents){
		QJsonObject documentObject;
		documentObject.insert(s_documentIdKey, QString(documentInfo.documentId));
		documentObject.insert(s_typeIdKey, QString(documentInfo.typeId));
		documentObject.insert(s_documentSourceRefKey, QString(documentInfo.documentSourceRef));
		documentObject.insert(s_nameKey, documentInfo.name);
		documentObject.insert(s_isReadOnlyKey, documentInfo.isReadOnly);
		documentObject.insert(s_singleDocumentInstanceKey, documentInfo.singleDocumentInstance);
		if (documentInfo.sourceRevision.IsValid()){
			documentObject.insert(s_sourceCurrentRevisionKey, documentInfo.sourceRevision.currentRevision);
			documentObject.insert(s_sourceLastRevisionKey, documentInfo.sourceRevision.lastRevision);
		}

		documentsArray.append(documentObject);
	}

	QJsonArray workspacesArray;
	for (auto workspaceIt = state.workspaceDocumentIds.constBegin(); workspaceIt != state.workspaceDocumentIds.constEnd(); ++workspaceIt){
		QJsonArray documentIdsArray;
		for (const QByteArray& documentId : workspaceIt.value()){
			documentIdsArray.append(QString(documentId));
		}

		QJsonObject workspaceObject;
		workspaceObject.insert(s_workspaceIdKey, QString(workspaceIt.key()));
		workspaceObject.insert(s_documentIdsKey, documentIdsArray);

		workspacesArray.append(workspaceObject);
	}

	QJsonObject rootObject;
	rootObject.insert(s_formatVersionKey, s_formatVersion);
	rootObject.insert(s_documentsKey, documentsArray);
	rootObject.insert(s_workspacesKey, workspacesArray);

	return rootObject;
}


bool CDocumentServiceCompBase::ServiceStateFromJson(const QJsonObject& rootObject, ServiceState& state)
{
	state.documents.clear();
	state.workspaceDocumentIds.clear();

	// The keys of an older format are not workspace keys: restored, they could hand the documents to another user
	if (rootObject.value(s_formatVersionKey).toInt() != s_formatVersion){
		return false;
	}

	const QJsonValue documentsValue = rootObject.value(s_documentsKey);
	const QJsonValue workspacesValue = rootObject.value(s_workspacesKey);
	if (!documentsValue.isArray() || !workspacesValue.isArray()){
		return false;
	}

	const QJsonArray documentsArray = documentsValue.toArray();
	for (const QJsonValue& documentValue : documentsArray){
		if (!documentValue.isObject()){
			return false;
		}

		const QJsonObject documentObject = documentValue.toObject();
		if (!documentObject.value(s_documentIdKey).isString()
					|| documentObject.value(s_documentIdKey).toString().isEmpty()
					|| !documentObject.value(s_typeIdKey).isString()
					|| !documentObject.value(s_documentSourceRefKey).isString()
					|| !documentObject.value(s_nameKey).isString()
					|| !documentObject.value(s_isReadOnlyKey).isBool()
					|| !documentObject.value(s_singleDocumentInstanceKey).isBool()){
			return false;
		}

		DocumentInfo documentInfo;
		documentInfo.documentId = documentObject.value(s_documentIdKey).toString().toUtf8();
		documentInfo.typeId = documentObject.value(s_typeIdKey).toString().toUtf8();
		documentInfo.documentSourceRef = documentObject.value(s_documentSourceRefKey).toString().toUtf8();
		documentInfo.name = documentObject.value(s_nameKey).toString();
		documentInfo.isReadOnly = documentObject.value(s_isReadOnlyKey).toBool();
		documentInfo.singleDocumentInstance = documentObject.value(s_singleDocumentInstanceKey).toBool();
		documentInfo.sourceRevision.currentRevision = static_cast<qint64>(documentObject.value(s_sourceCurrentRevisionKey).toDouble(-1));
		documentInfo.sourceRevision.lastRevision = static_cast<qint64>(documentObject.value(s_sourceLastRevisionKey).toDouble(-1));

		if (state.documents.contains(documentInfo.documentId)){
			return false;
		}

		state.documents.insert(documentInfo.documentId, documentInfo);
	}

	const QJsonArray workspacesArray = workspacesValue.toArray();
	for (const QJsonValue& workspaceValue : workspacesArray){
		if (!workspaceValue.isObject()){
			return false;
		}

		const QJsonObject workspaceObject = workspaceValue.toObject();
		const QJsonValue workspaceIdValue = workspaceObject.value(s_workspaceIdKey);
		const QJsonValue documentIdsValue = workspaceObject.value(s_documentIdsKey);
		if (!workspaceIdValue.isString() || !documentIdsValue.isArray()){
			return false;
		}

		QByteArrayList documentIds;

		const QJsonArray documentIdsArray = documentIdsValue.toArray();
		for (const QJsonValue& documentIdValue : documentIdsArray){
			if (!documentIdValue.isString()){
				return false;
			}

			const QByteArray documentId = documentIdValue.toString().toUtf8();
			if (!state.documents.contains(documentId)){
				return false;
			}

			documentIds.append(documentId);
		}

		state.workspaceDocumentIds.insert(workspaceIdValue.toString().toUtf8(), documentIds);
	}

	return true;
}


bool CDocumentServiceCompBase::IsStatePersistenceEnabled() const
{
	return m_statePersistenceEnablerCompPtr.IsValid() && m_statePersistenceEnablerCompPtr->IsEnabled();
}


void CDocumentServiceCompBase::RemovePersistedDocumentData() const
{
	if (!m_persistUndoManagerFactPtr.IsValid() || !m_undoManagerFactPtr.IsValid()){
		return;
	}

	idoc::IUndoManagerUniquePtr undoManagerPtr = CreateUndoManager();
	IPersistentUndoManager* persistentUndoManagerPtr = dynamic_cast<IPersistentUndoManager*>(undoManagerPtr.GetPtr());
	if (persistentUndoManagerPtr == nullptr){
		return;
	}

	if (!persistentUndoManagerPtr->RemoveAllDocumentContexts()){
		SendErrorMessage(0, QStringLiteral("Cannot remove persisted data of the documents"));
	}
}


QString CDocumentServiceCompBase::GetStateFilePath() const
{
	return m_stateFilePathCompPtr.IsValid() ? m_stateFilePathCompPtr->GetPath() : QString();
}


bool CDocumentServiceCompBase::RestoreServiceState(const ServiceState& state)
{
	istd::CChangeNotifier notifier(this);

	RemoveAllDocuments();

	for (auto workspaceIt = state.workspaceDocumentIds.constBegin(); workspaceIt != state.workspaceDocumentIds.constEnd(); ++workspaceIt){
		const QByteArray& workspaceId = workspaceIt.key();
		for (const QByteArray& documentId : workspaceIt.value()){
			RestoreDocument(state.documents.value(documentId), workspaceId);
		}
	}

	return true;
}


void CDocumentServiceCompBase::RemoveAllDocuments()
{
	QMutexLocker locker(&m_mutex);
	QSet<int> undoModelIds;

	for (auto docIt = m_documents.constBegin(); docIt != m_documents.constEnd(); ++docIt){
		if (docIt.value().undoManagerModelId >= 0){
			undoModelIds.insert(docIt.value().undoManagerModelId);
		}
	}
	for (int modelId : undoModelIds){
		m_undoManagerObserver.UnregisterModel(modelId);
	}

	ClearDocuments();
}


void CDocumentServiceCompBase::RequestSaveToFile(const QString& filePath)
{
	if (filePath.isEmpty()){
		return;
	}

	bool shouldQueueProcessing = false;
	{
		QMutexLocker locker(&m_saveRequestMutex);
		m_lastRequestedStateFilePath = filePath;
		if (!m_isSaveRequestProcessingQueued){
			m_isSaveRequestProcessingQueued = true;
			shouldQueueProcessing = true;
		}
	}

	if (!shouldQueueProcessing){
		return;
	}

	std::weak_ptr<std::atomic<bool>> aliveGuard(m_isAlive);
	QMetaObject::invokeMethod(
		this,
		[this, aliveGuard] {
			auto isAlive = aliveGuard.lock();
			if (!isAlive || !isAlive->load()){
				return;
			}

			ProcessSaveRequests();
		},
		Qt::QueuedConnection);
}


void CDocumentServiceCompBase::ProcessSaveRequests()
{
	QString filePath;
	{
		QMutexLocker locker(&m_saveRequestMutex);
		filePath = m_lastRequestedStateFilePath;
		m_lastRequestedStateFilePath.clear();
		m_isSaveRequestProcessingQueued = false;
	}

	if (!filePath.isEmpty()){
		SaveToFile(filePath);
	}
}


bool CDocumentServiceCompBase::RestoreSharedDocument(const DocumentInfo& documentInfo, const QByteArray& workspaceId)
{
	QMutexLocker locker(&m_mutex);

	// The same document was already restored for another workspace
	if (m_documents.contains(documentInfo.documentId)){
		InsertDocument(workspaceId, documentInfo.documentId);

		return true;
	}

	if (!IsSingleCopyMode() || documentInfo.documentSourceRef.isEmpty()){
		return false;
	}

	for (auto documentIt = m_documents.constBegin(); documentIt != m_documents.constEnd(); ++documentIt){
		if (documentIt.value().documentSourceRef == documentInfo.documentSourceRef){
			InsertDocument(workspaceId, documentIt.key());

			return true;
		}
	}

	return false;
}


bool CDocumentServiceCompBase::RestoreDocument(const DocumentInfo& documentInfo, const QByteArray& workspaceId)
{
	if (RestoreSharedDocument(documentInfo, workspaceId)){
		return true;
	}

	if (documentInfo.typeId.isEmpty()){
		return false;
	}

	istd::IChangeableSharedPtr objectPtr;
	imtbase::IUpdateRevisionBase::RevisionState sourceRevision;
	if (!documentInfo.documentSourceRef.isEmpty()){
		sourceRevision = GetSourceRevision(documentInfo.documentSourceRef);
		objectPtr = CreateObjectFromSourceRef(documentInfo.typeId, documentInfo.documentSourceRef);
	}

	if (!objectPtr.IsValid()){
		objectPtr.FromUnique(CreateObject(documentInfo.typeId));
	}

	if (!objectPtr.IsValid()){
		return false;
	}

	idoc::IUndoManagerSharedPtr undoManagerPtr;
	undoManagerPtr.FromUnique(std::move(CreateUndoManager()));
	if (!undoManagerPtr.IsValid()){
		return false;
	}

	WorkingDocument document;
	document.typeId = documentInfo.typeId;
	document.documentSourceRef = documentInfo.documentSourceRef;
	document.name = documentInfo.name;
	document.isReadOnly = documentInfo.isReadOnly;
	document.objectPtr = objectPtr;
	document.undoManagerPtr = undoManagerPtr;
	document.isDirty = false;
	document.isLoading = true;
	document.singleDocumentInstance = documentInfo.singleDocumentInstance;
	document.undoManagerModelId = -1;
	document.sourceRevision = sourceRevision;

	{
		QMutexLocker locker(&m_mutex);
		InsertDocument(workspaceId, documentInfo.documentId) = document;
	}

	WorkingDocument& registeredDocument = m_documents[documentInfo.documentId];
	InitializeDocumentObservers(registeredDocument, workspaceId, documentInfo.documentId);
	registeredDocument.isDirty = IsDocumentDirty(registeredDocument);
	registeredDocument.isLoading = false;

	// The restored unsaved changes were made on the revision that was opened, not on the one that is stored now
	if (registeredDocument.isDirty && documentInfo.sourceRevision.IsValid()){
		registeredDocument.sourceRevision = documentInfo.sourceRevision;
	}

	return true;
}


} // namespace imtdoc
