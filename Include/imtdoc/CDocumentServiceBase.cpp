// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdoc/CDocumentServiceBase.h>


// STL includes
#include <functional>

// Qt includes
#include <QtCore/QCoreApplication>
#include <QtCore/QUuid>
#include <QtCore/QThread>

// ACF includes
#include <imod/IModel.h>
#include <imod/IObserver.h>
#include <istd/CChangeGroup.h>
#include <istd/CChangeNotifier.h>

// ImtCore includes
#include <imtdoc/CDocumentChangedEvent.h>
#include <imtdoc/CDocumentClosedEvent.h>
#include <imtdoc/CDocumentCreatedEvent.h>
#include <imtdoc/CDocumentDataLoadedEvent.h>
#include <imtdoc/CDocumentOpenedEvent.h>
#include <imtdoc/CDocumentRenamedEvent.h>
#include <imtdoc/CDocumentSavedAsEvent.h>
#include <imtdoc/CDocumentSavedEvent.h>
#include <imtdoc/CDocumentUndoRedoChangedEvent.h>
#include <imtdoc/IPersistentUndoManager.h>


namespace imtdoc
{


// public methods

CDocumentServiceBase::CDocumentServiceBase()
	:m_undoManagerObserver(*this),
	m_isAlive(std::make_shared<std::atomic<bool>>(true))
{
}


CDocumentServiceBase::~CDocumentServiceBase()
{
	m_isAlive->store(false);

	QList<QPointer<QThread>> workerThreads;
	{
		QMutexLocker locker(&m_workerThreadsMutex);
		workerThreads = m_workerThreads;
	}

	for (const QPointer<QThread>& threadPtr : workerThreads){
		if (threadPtr.isNull()){
			continue;
		}

		if (threadPtr.data() == QThread::currentThread()){
			continue;
		}

		threadPtr->quit();
		threadPtr->wait();
	}

	// Complete all pending tasks so that any thread blocked in
	// WaitForTaskFinished is unblocked before destruction continues.
	{
		QMutexLocker locker(&m_tasksMutex);
		for (auto it = m_pendingTasks.begin(); it != m_pendingTasks.end(); ++it){
			auto& taskContext = it.value();
			QMutexLocker taskLocker(&taskContext->mutex);
			if (!taskContext->isFinished){
				taskContext->result = TaskResult{OS_FAILED, QByteArray(), QStringLiteral("Service destroyed")};
				taskContext->isFinished = true;
				taskContext->condition.wakeAll();
			}
		}
		m_pendingTasks.clear();
	}

	QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
	QCoreApplication::processEvents(QEventLoop::AllEvents);
}


// reimplemented (imtdoc::IDocumentService)

QByteArray CDocumentServiceBase::BeginDocumentTask(
			TaskType taskType,
			const TaskParams& params,
			Error* errorPtr)
{
	QByteArray taskId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);

	auto context = std::make_shared<TaskContext>();
	{
		QMutexLocker locker(&m_tasksMutex);
		m_pendingTasks[taskId] = context;
	}

	switch (taskType){
		case TT_NEW:
			DoCreateNewDocument(taskId, params);
			break;
		case TT_OPEN:
			DoOpenDocument(taskId, params);
			break;
		case TT_SAVE:
			DoSaveDocument(taskId, params);
			break;
		case TT_CLOSE:
			DoCloseDocument(taskId, params);
			break;
		default:
			CompleteTask(taskId, TaskResult{OS_FAILED, QByteArray(), QStringLiteral("Unknown task type")});
			break;
	}

	// If the task already completed with an error during setup
	// and the caller provided an Error pointer, propagate it.
	{
		QMutexLocker locker(&context->mutex);
		if (context->isFinished && context->result.status != OS_OK){
			if (errorPtr != nullptr){
				errorPtr->status = context->result.status;
				errorPtr->message = context->result.errorMessage;
			}
		}
	}

	return taskId;
}


IDocumentService::TaskResult CDocumentServiceBase::WaitForTaskFinished(const QByteArray& taskId)
{
	std::shared_ptr<TaskContext> taskContext;
	{
		QMutexLocker locker(&m_tasksMutex);
		auto it = m_pendingTasks.find(taskId);
		if (it == m_pendingTasks.end()){
			return TaskResult{OS_FAILED, QByteArray(), QStringLiteral("Unknown task ID")};
		}
		taskContext = it.value();
	}

	// If called from the main / GUI thread we must keep the event loop
	// alive so that completion handlers posted via QueuedConnection
	// (QThread::finished → QCoreApplication) can still fire.
	QCoreApplication* appPtr = QCoreApplication::instance();
	if (appPtr != nullptr && QThread::currentThread() == appPtr->thread()){
		while (true){
			{
				QMutexLocker locker(&taskContext->mutex);
				if (taskContext->isFinished){
					break;
				}
			}
			QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
		}
	}
	else{
		QMutexLocker locker(&taskContext->mutex);
		while (!taskContext->isFinished){
			taskContext->condition.wait(&taskContext->mutex);
		}
	}

	TaskResult result = taskContext->result;

	{
		QMutexLocker locker(&m_tasksMutex);
		m_pendingTasks.remove(taskId);
	}

	return result;
}


// reimplemented (imtdoc::IDocumentService) — synchronous helpers

IDocumentService::DocumentList CDocumentServiceBase::GetOpenedDocumentList(const QByteArray& workspaceId) const
{
	QMutexLocker locker(&m_mutex);

	DocumentList list;

	for (const QByteArray& id : GetWorkspaceDocumentIds(workspaceId)){
		const WorkingDocument* workingDocumentPtr = FindDocument(workspaceId, id);
		if (workingDocumentPtr == nullptr){
			continue;
		}

		DocumentListItem info;
		info.documentId = id;
		info.typeId = workingDocumentPtr->typeId;
		info.documentSourceRef = workingDocumentPtr->documentSourceRef;
		info.name = workingDocumentPtr->name;
		info.isDirty = workingDocumentPtr->isDirty;
		info.hasNameProvider = HasDocumentNameProvider(workingDocumentPtr->typeId);
		info.isLoading = workingDocumentPtr->isLoading;
		info.singleDocumentInstance = workingDocumentPtr->singleDocumentInstance;
		info.isReadOnly = workingDocumentPtr->isReadOnly;

		list.append(info);
	}

	return list;
}


// protected methods — reimplemented (imtdoc::IDocumentService)

IDocumentService::OperationStatus CDocumentServiceBase::AccessDocument(
			const QByteArray& workspaceId,
			const QByteArray& documentId,
			IDocumentAccessor& accessor)
{
	QMutexLocker locker(&m_mutex);

	OperationStatus validationStatus;
	if (!ValidateInputParams(workspaceId, documentId, validationStatus)){
		return validationStatus;
	}

	WorkingDocument& workingDocument = m_documents[documentId];

	if (workingDocument.isLoading || !workingDocument.objectPtr.IsValid()){
		return OS_FAILED;
	}

	istd::IChangeable& document = *workingDocument.objectPtr;

	if (accessor.IsReadOnlyAccess()){
		return accessor.Access(document) ? OS_OK : OS_FAILED;
	}

	if (workingDocument.isReadOnly){
		return OS_FAILED;
	}

	istd::CChangeGroup changeGroup(&document);

	return accessor.Access(document) ? OS_OK : OS_FAILED;
}


// protected methods — task dispatch

void CDocumentServiceBase::DoCreateNewDocument(const QByteArray& taskId, const TaskParams& params)
{
	idoc::IUndoManagerSharedPtr undoManagerPtr;
	undoManagerPtr.FromUnique(std::move(CreateUndoManager()));
	if (!undoManagerPtr.IsValid()){
		CompleteTask(taskId, TaskResult{OS_FAILED, QByteArray(), QStringLiteral("Failed to create undo manager")});
		return;
	}

	QByteArray documentId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);

	istd::CChangeNotifier notifier(this);

	QString documentName;
	{
		QMutexLocker locker(&m_mutex);
		WorkingDocument& doc = InsertDocument(params.workspaceId, documentId);
		doc.typeId = params.documentTypeId;
		doc.undoManagerPtr = undoManagerPtr;
		doc.isDirty = true;
		doc.name = params.documentName;
		doc.isLoading = true;
		doc.singleDocumentInstance = params.singleDocumentInstance;
		doc.proposedSourceDocumentId = params.proposedSourceDocumentId;
		documentName = doc.name;
	}

	for (IDocumentServiceEventHandler* handlerPtr : GetDocumentServiceEventHandlers()){
		if (handlerPtr != nullptr){
			CDocumentCreatedEvent event(
						params.workspaceId,
						documentId,
						params.documentTypeId,
						documentName,
						QByteArray(),
						true);
			handlerPtr->ProcessEvent(&event);
		}
	}

	// Create object asynchronously in a separate thread
	QByteArray workspaceId = params.workspaceId;
	QByteArray documentTypeId = params.documentTypeId;
	const istd::IChangeable* defaultDataPtr = params.defaultDataPtr;
	const iprm::IParamsSet* initParamsPtr = params.initParamsPtr;
	QThread* thread = new QThread();
	QObject* worker = new QObject();
	worker->moveToThread(thread);
	{
		QMutexLocker locker(&m_workerThreadsMutex);
		m_workerThreads.append(QPointer<QThread>(thread));
	}

	std::weak_ptr<std::atomic<bool>> aliveGuard(m_isAlive);
	QObject::connect(
		thread,
		&QThread::started,
		worker,
		std::bind(
					&CDocumentServiceBase::OnCreateDocumentThreadStarted,
					this,
					aliveGuard,
					documentTypeId,
					workspaceId,
					documentId,
					taskId,
					worker,
					defaultDataPtr));

	// Initialize observers and fire events in the main thread after background work completes
	QObject::connect(
		thread,
		&QThread::finished,
		QCoreApplication::instance(),
		std::bind(
					&CDocumentServiceBase::OnCreateDocumentThreadFinished,
					this,
					aliveGuard,
					workspaceId,
					documentId,
					taskId,
					initParamsPtr));

	QObject::connect(worker, &QObject::destroyed, thread, &QThread::quit, Qt::DirectConnection);
	QObject::connect(thread, &QThread::finished, thread, &QObject::deleteLater);

	thread->start();
}


void CDocumentServiceBase::OnCreateDocumentThreadStarted(
	const std::weak_ptr<std::atomic<bool>>& aliveGuard,
	const QByteArray& documentTypeId,
	const QByteArray& workspaceId,
	const QByteArray& documentId,
	const QByteArray& taskId,
	QObject* worker,
	const istd::IChangeable* defaultDataPtr)
{
	auto isAlive = aliveGuard.lock();
	if (!isAlive || !isAlive->load()){
		CompleteTask(taskId, TaskResult{OS_FAILED, QByteArray(), QStringLiteral("Service destroyed")});
		worker->deleteLater();
		return;
	}

	istd::IChangeableSharedPtr objectPtr = CreateObject(documentTypeId);

	isAlive = aliveGuard.lock();
	if (!isAlive || !isAlive->load()){
		CompleteTask(taskId, TaskResult{OS_FAILED, QByteArray(), QStringLiteral("Service destroyed")});
		worker->deleteLater();
		return;
	}

	{
		QMutexLocker locker(&m_mutex);
		WorkingDocument* docPtr = FindDocument(workspaceId, documentId);

		if (docPtr != nullptr){
			if (objectPtr.IsValid()){
				if (defaultDataPtr != nullptr){
					bool retVal = objectPtr->CopyFrom(*defaultDataPtr);
					Q_ASSERT_X(retVal, Q_FUNC_INFO, "Unable to copy from default data");

					if (!retVal){
						docPtr->isLoading = false;
						CompleteTask(taskId, TaskResult{ OS_FAILED, QByteArray(), QStringLiteral("Object creation failed") });
						worker->deleteLater();
						return;
					}
				}

				docPtr->objectPtr = objectPtr;
			}
			else{
				// Creation failed - close the document and notify client
				docPtr->isLoading = false;
				CloseDocumentInternal(workspaceId, documentId);
				CompleteTask(taskId, TaskResult{ OS_FAILED, QByteArray(), QStringLiteral("Object creation failed") });
				worker->deleteLater();
				return;
			}
		}
	}

	worker->deleteLater();
}


void CDocumentServiceBase::OnCreateDocumentThreadFinished(
	const std::weak_ptr<std::atomic<bool>>& aliveGuard,
	const QByteArray& workspaceId,
	const QByteArray& documentId,
	const QByteArray& taskId,
	const iprm::IParamsSet* initParamsPtr)
{
	auto isAlive = aliveGuard.lock();
	if (!isAlive || !isAlive->load()){
		return;
	}

	{
		QMutexLocker locker(&m_mutex);
		WorkingDocument* docPtr = FindDocument(workspaceId, documentId);

		if (docPtr == nullptr || !docPtr->objectPtr.IsValid() || !docPtr->isLoading){
			return;
		}

		QString errorMessage;
		if (!OnDocumentCreated(docPtr->typeId, initParamsPtr, *docPtr->objectPtr, errorMessage)){
			docPtr->isLoading = false;
			CloseDocumentInternal(workspaceId, documentId);
			if (errorMessage.isEmpty()){
				errorMessage = QStringLiteral("Document initialization failed");
			}
			CompleteTask(taskId, TaskResult{OS_FAILED, QByteArray(), errorMessage});
			return;
		}

		InitializeDocumentObservers(*docPtr, workspaceId, documentId);
	}

	OnDocumentDataLoaded(workspaceId, documentId);

	CompleteTask(taskId, TaskResult{OS_OK, documentId, QString()});
}


void CDocumentServiceBase::DoOpenDocument(const QByteArray& taskId, const TaskParams& /*params*/)
{
	CompleteTask(taskId, TaskResult{OS_FAILED, QByteArray(), QStringLiteral("Open not supported by base class")});
}


void CDocumentServiceBase::DoSaveDocument(const QByteArray& taskId, const TaskParams& /*params*/)
{
	CompleteTask(taskId, TaskResult{OS_FAILED, QByteArray(), QStringLiteral("Save not supported by base class")});
}


void CDocumentServiceBase::DoCloseDocument(const QByteArray& taskId, const TaskParams& params)
{
	OperationStatus status = CloseDocumentInternal(params.workspaceId, params.documentId);
	QString message;
	if (status != OS_OK){
		switch (status){
			case OS_INVALID_WORKSPACE_ID:
				message = QStringLiteral("Invalid workspace ID");
				break;
			case OS_INVALID_DOCUMENT_ID:
				message = QStringLiteral("Invalid document ID");
				break;
			default:
				message = QStringLiteral("Close failed");
				break;
		}
	}
	CompleteTask(taskId, TaskResult{status, params.documentId, message});
}


IDocumentService::OperationStatus CDocumentServiceBase::CloseDocumentInternal(
			const QByteArray& workspaceId,
			const QByteArray& documentId)
{
	QByteArray typeId;
	QByteArray documentSourceRef;
	QString name;
	bool isDirty = false;

	{
		QMutexLocker locker(&m_mutex);

		OperationStatus validationStatus;
		if (!ValidateInputParams(workspaceId, documentId, validationStatus)){
			return validationStatus;
		}

		istd::CChangeNotifier notifier(this);

		WorkingDocument* workingDocumentPtr = &m_documents[documentId];

		const bool isLastWorkspace = GetDocumentWorkspaceIds(documentId).count() <= 1;
		if (isLastWorkspace){
			if (workingDocumentPtr->undoManagerModelId >= 0){
				m_undoManagerObserver.UnregisterModel(workingDocumentPtr->undoManagerModelId);
				workingDocumentPtr->undoManagerModelId = -1;
			}

			imod::IModel* modelPtr = dynamic_cast<imod::IModel*>(workingDocumentPtr->undoManagerPtr.GetPtr());
			if (modelPtr != nullptr){
				modelPtr->DetachAllObservers();
			}
		}

		typeId = workingDocumentPtr->typeId;
		documentSourceRef = workingDocumentPtr->documentSourceRef;
		name = workingDocumentPtr->name;
		isDirty = workingDocumentPtr->isDirty;

		RemoveDocument(workspaceId, documentId);
	}

	for (IDocumentServiceEventHandler* handlerPtr : GetDocumentServiceEventHandlers()){
		if (handlerPtr != nullptr){
			CDocumentClosedEvent event(
				workspaceId,
				documentId,
				typeId,
				name,
				documentSourceRef,
				isDirty);
			handlerPtr->ProcessEvent(&event);
		}
	}

	return OS_OK;
}


void CDocumentServiceBase::CompleteTask(const QByteArray& taskId, const TaskResult& result)
{
	std::shared_ptr<TaskContext> context;
	{
		QMutexLocker locker(&m_tasksMutex);
		auto it = m_pendingTasks.find(taskId);
		if (it == m_pendingTasks.end()){
			return;
		}
		context = it.value();
	}

	QMutexLocker locker(&context->mutex);
	context->result = result;
	context->isFinished = true;
	context->condition.wakeAll();
}


IDocumentService::OperationStatus CDocumentServiceBase::GetDocumentName(
			const QByteArray& workspaceId,
			const QByteArray& documentId,
			QString& documentName) const
{

	QMutexLocker locker(&m_mutex);

	OperationStatus validationStatus;
	if (!ValidateInputParams(workspaceId, documentId, validationStatus)){
		return validationStatus;
	}

	documentName = m_documents[documentId].name;

	return OS_OK;
}


IDocumentService::OperationStatus CDocumentServiceBase::SetDocumentName(
			const QByteArray& workspaceId,
			const QByteArray& documentId,
			const QString& documentName)
{
	QByteArray typeId;
	QByteArray documentSourceRef;
	bool isDirty = false;
	QByteArrayList workspaceIds;

	istd::CChangeNotifier notifier(this);

	{
		QMutexLocker locker(&m_mutex);

		OperationStatus validationStatus;
		if (!ValidateInputParams(workspaceId, documentId, validationStatus)){
			return validationStatus;
		}

		WorkingDocument& document = m_documents[documentId];
		if (document.isReadOnly){
			notifier.Abort();

			return OS_FAILED;
		}

		if (document.name == documentName){
			notifier.Abort();

			return OS_OK;
		}

		document.name = documentName;

		typeId = document.typeId;
		documentSourceRef = document.documentSourceRef;
		isDirty = document.isDirty;
		workspaceIds = GetDocumentWorkspaceIds(documentId);
	}

	// Notify every workspace holding the document
	for (const QByteArray& documentWorkspaceId : workspaceIds){
		for (IDocumentServiceEventHandler* handlerPtr : GetDocumentServiceEventHandlers()){
			if (handlerPtr != nullptr){
				CDocumentRenamedEvent event(
							documentWorkspaceId,
							documentId,
							typeId,
							documentName,
							documentSourceRef,
							isDirty);
				handlerPtr->ProcessEvent(&event);
			}
		}
	}

	return OS_OK;
}


const istd::IChangeable* CDocumentServiceBase::GetDocumentPtr(const QByteArray& workspaceId, const QByteArray& documentId) const
{
	OperationStatus retVal;

	QMutexLocker locker(&m_mutex);

	if (!ValidateInputParams(workspaceId, documentId, retVal)){
		return nullptr;
	}

	const WorkingDocument& document = m_documents[documentId];
	if (document.isLoading){
		return nullptr;
	}

	return document.objectPtr.GetPtr();
}


IDocumentService::OperationStatus CDocumentServiceBase::GetDocumentData(
			const QByteArray& workspaceId,
			const QByteArray& documentId,
			istd::IChangeableSharedPtr& documentPtr) const
{
	QMutexLocker locker(&m_mutex);
	OperationStatus validationStatus;
	if (!ValidateInputParams(workspaceId, documentId, validationStatus)){
		return validationStatus;
	}

	WorkingDocument& workingDocument = m_documents[documentId];

	if (workingDocument.isLoading){
		return OS_FAILED;
	}

	documentPtr = CreateObject(workingDocument.typeId);
	if (!documentPtr.IsValid()){
		return OS_FAILED;
	}

	if (!documentPtr->CopyFrom(*workingDocument.objectPtr)){
		return OS_FAILED;
	}

	return OS_OK;
}


IDocumentService::OperationStatus CDocumentServiceBase::SetDocumentData(
			const QByteArray& workspaceId,
			const QByteArray& documentId,
			const istd::IChangeable& document)
{
	QMutexLocker locker(&m_mutex);

	OperationStatus validationStatus;
	if (!ValidateInputParams(workspaceId, documentId, validationStatus)){
		return validationStatus;
	}

	WorkingDocument* workingDocumentPtr = &m_documents[documentId];

	if (workingDocumentPtr->isLoading || workingDocumentPtr->isReadOnly){
		return OS_FAILED;
	}

	bool isCopySuccessful = workingDocumentPtr->objectPtr->CopyFrom(document);

	return isCopySuccessful ? OS_OK : OS_FAILED;
}


IDocumentService::OperationStatus CDocumentServiceBase::ExecuteDocumentMethod(
			const QByteArray& workspaceId,
			const QByteArray& documentId,
			const CDocumentMethod& method)
{
	QMutexLocker locker(&m_mutex);

	OperationStatus validationStatus;
	if (!ValidateInputParams(workspaceId, documentId, validationStatus)){
		return validationStatus;
	}

	WorkingDocument& workingDocument = m_documents[documentId];

	if (workingDocument.isLoading || workingDocument.isReadOnly){
		return OS_FAILED;
	}

	return method(*workingDocument.objectPtr) ? OS_OK : OS_FAILED;
}


IDocumentService::OperationStatus CDocumentServiceBase::GetDocumentUndoManager(
			const QByteArray& workspaceId,
			const QByteArray& documentId,
			idoc::IUndoManager*& undoManagerPtr) const
{
	undoManagerPtr = nullptr;

	QMutexLocker locker(&m_mutex);
	OperationStatus validationStatus;
	if (!ValidateInputParams(workspaceId, documentId, validationStatus)){
		return validationStatus;
	}

	undoManagerPtr = m_documents[documentId].isReadOnly ?
		nullptr : m_documents[documentId].undoManagerPtr.GetPtr();

	return OS_OK;
}


IDocumentService::OperationStatus CDocumentServiceBase::RegisterDocumentObserver(
			const QByteArray& workspaceId,
			const QByteArray& documentId,
			imod::IObserver& observer)
{
	istd::IChangeableSharedPtr objectPtr;
	{
		QMutexLocker locker(&m_mutex);

		OperationStatus validationStatus;
		if (!ValidateInputParams(workspaceId, documentId, validationStatus)){
			return validationStatus;
		}

		objectPtr = m_documents[documentId].objectPtr;
	}

	imod::IModel* modelPtr = dynamic_cast<imod::IModel*>(objectPtr.GetPtr());
	if (modelPtr == nullptr){
		return OS_FAILED;
	}

	if (modelPtr->IsAttached(&observer)){
		return OS_FAILED;
	}

	bool isObserverAttached = modelPtr->AttachObserver(&observer);

	return isObserverAttached ? OS_OK : OS_FAILED;
}


IDocumentService::OperationStatus CDocumentServiceBase::UnregisterDocumentObserver(
			const QByteArray& workspaceId,
			const QByteArray& documentId,
			imod::IObserver& observer)
{
	istd::IChangeableSharedPtr objectPtr;
	{
		QMutexLocker locker(&m_mutex);

		OperationStatus validationStatus;
		if (!ValidateInputParams(workspaceId, documentId, validationStatus)){
			return validationStatus;
		}

		objectPtr = m_documents[documentId].objectPtr;
	}

	imod::IModel* modelPtr = dynamic_cast<imod::IModel*>(objectPtr.GetPtr());
	if (modelPtr == nullptr){
		return OS_FAILED;
	}

	if (!modelPtr->IsAttached(&observer)){
		return OS_FAILED;
	}

	modelPtr->DetachObserver(&observer);

	return OS_OK;
}


// reimplemented (iser::ISerializable)

bool CDocumentServiceBase::Serialize(iser::IArchive& /*archive*/)
{
	return false;
}


// protected methods

bool CDocumentServiceBase::ValidateInputParams(const QByteArray& workspaceId, const QByteArray& documentId, OperationStatus& status) const
{
	if (!m_workspaceDocumentIds.contains(workspaceId)){
		status = OS_INVALID_WORKSPACE_ID;

		return false;
	}

	if (FindDocument(workspaceId, documentId) == nullptr){
		status = OS_INVALID_DOCUMENT_ID;

		return false;
	}

	return true;
}


int CDocumentServiceBase::GetUndoManagerNextModelId(const QByteArray& /*workspaceId*/)
{
	QSet<int> ids;

	// Collect model IDs from ALL documents to avoid collisions:
	// m_undoManagerObserver is shared globally.
	for (auto docIt = m_documents.constBegin(); docIt != m_documents.constEnd(); ++docIt){
		ids += docIt.value().undoManagerModelId;
	}

	int retVal = 0;
	while (true){
		if (!ids.contains(retVal)){
			return retVal;
		}

		retVal++;
	}
}


void CDocumentServiceBase::InitializeDocumentObservers(
			WorkingDocument& document,
			const QByteArray& workspaceId,
			const QByteArray& documentId)
{
	imod::IModel* modelPtr = dynamic_cast<imod::IModel*>(document.objectPtr.GetPtr());
	imod::IModel* undoModelPtr = dynamic_cast<imod::IModel*>(document.undoManagerPtr.GetPtr());
	imod::IObserver* undoObserverPtr = dynamic_cast<imod::IObserver*>(document.undoManagerPtr.GetPtr());

	if (modelPtr != nullptr){
		if (undoObserverPtr != nullptr){
			modelPtr->AttachObserver(undoObserverPtr);
		}

		modelPtr->AttachObserver(this);
	}

	// the stored state is the document as loaded from its source: unsaved changes the context restores stay unsaved
	document.undoManagerPtr->StoreDocumentState();

	imtdoc::IPersistentUndoManager* persistentUndoManagerPtr = dynamic_cast<imtdoc::IPersistentUndoManager*>(document.undoManagerPtr.GetPtr());
	if (persistentUndoManagerPtr != nullptr){
		persistentUndoManagerPtr->InitializeDocumentContext(documentId, document.typeId);
	}

	int undoManagerModelId = GetUndoManagerNextModelId(workspaceId);
	document.undoManagerModelId = undoManagerModelId;
	if (undoModelPtr != nullptr){
		m_undoManagerObserver.RegisterModel(undoModelPtr, undoManagerModelId);
	}
}


CDocumentServiceBase::WorkingDocument* CDocumentServiceBase::FindDocument(
	const QByteArray& workspaceId, const QByteArray& documentId)
{
	if (!m_workspaceDocumentIds.value(workspaceId).contains(documentId)){
		return nullptr;
	}

	auto it = m_documents.find(documentId);
	if (it == m_documents.end()){
		return nullptr;
	}

	return &it.value();
}


const CDocumentServiceBase::WorkingDocument* CDocumentServiceBase::FindDocument(
			const QByteArray& workspaceId,
			const QByteArray& documentId) const
{
	return const_cast<CDocumentServiceBase*>(this)->FindDocument(workspaceId, documentId);
}


bool CDocumentServiceBase::FindDocument(int undoManagerModelId, QByteArray& outDocumentId) const
{
	for (auto documentIt = m_documents.constBegin(); documentIt != m_documents.constEnd(); ++documentIt){
		if (documentIt.value().undoManagerModelId == undoManagerModelId){
			outDocumentId = documentIt.key();

			return true;
		}
	}

	return false;
}


CDocumentServiceBase::WorkingDocument& CDocumentServiceBase::InsertDocument(
			const QByteArray& workspaceId,
			const QByteArray& documentId)
{
	QByteArrayList& workspaceDocumentIds = m_workspaceDocumentIds[workspaceId];
	if (!workspaceDocumentIds.contains(documentId)){
		workspaceDocumentIds.append(documentId);
	}

	return m_documents[documentId];
}


void CDocumentServiceBase::RemoveDocument(const QByteArray& workspaceId, const QByteArray& documentId)
{
	auto workspaceIt = m_workspaceDocumentIds.find(workspaceId);
	if (workspaceIt == m_workspaceDocumentIds.end() || workspaceIt.value().removeAll(documentId) == 0){
		return;
	}

	if (workspaceIt.value().isEmpty()){
		m_workspaceDocumentIds.erase(workspaceIt);
	}

	if (GetDocumentWorkspaceIds(documentId).isEmpty()){
		m_documents.remove(documentId);
	}
}


void CDocumentServiceBase::ClearDocuments()
{
	m_documents.clear();
	m_workspaceDocumentIds.clear();
}


QByteArrayList CDocumentServiceBase::GetWorkspaceDocumentIds(const QByteArray& workspaceId) const
{
	return m_workspaceDocumentIds.value(workspaceId);
}


QByteArrayList CDocumentServiceBase::GetDocumentWorkspaceIds(const QByteArray& documentId) const
{
	QByteArrayList retVal;

	for (auto workspaceIt = m_workspaceDocumentIds.constBegin(); workspaceIt != m_workspaceDocumentIds.constEnd(); ++workspaceIt){
		if (workspaceIt.value().contains(documentId)){
			retVal.append(workspaceIt.key());
		}
	}

	return retVal;
}


bool CDocumentServiceBase::IsDocumentDirty(const WorkingDocument& document)
{
	if (document.documentSourceRef.isEmpty()){
		return true;
	}

	return document.undoManagerPtr.IsValid()
				&& document.undoManagerPtr->GetDocumentChangeFlag() != idoc::IDocumentStateComparator::DCF_EQUAL;
}


void CDocumentServiceBase::OnDocumentDataLoaded(
			const QByteArray& workspaceId,
			const QByteArray& documentId)
{
	QByteArray typeId;
	QString name;
	QByteArray documentSourceRef;
	bool isDirty = false;

	{
		QMutexLocker locker(&m_mutex);
		WorkingDocument* documentPtr = FindDocument(workspaceId, documentId);
		if (documentPtr == nullptr){
			return;
		}

		typeId = documentPtr->typeId;
		documentSourceRef = documentPtr->documentSourceRef;
		name = documentPtr->name;
		isDirty = documentPtr->isDirty;
	}

	{
		QMutexLocker locker(&m_mutex);
		WorkingDocument* documentPtr = FindDocument(workspaceId, documentId);
		if (documentPtr != nullptr){
			documentPtr->isLoading = false;
		}
	}

	for (IDocumentServiceEventHandler* handlerPtr : GetDocumentServiceEventHandlers()){
		if (handlerPtr != nullptr){
			CDocumentDataLoadedEvent event(
						workspaceId,
						documentId,
						typeId,
						name,
						documentSourceRef,
						isDirty);
			handlerPtr->ProcessEvent(&event);
		}
	}
}


void CDocumentServiceBase::OnUndoManagerChanged(int modelId)
{
	QByteArray documentId;
	QByteArrayList workspaceIds;
	QByteArray docTypeId;
	QString docName;
	QByteArray documentSourceRef;
	bool newIsDirty = false;
	idoc::IUndoManagerSharedPtr docUndoManagerPtr;

	{
		QMutexLocker locker(&m_mutex);

		if (!FindDocument(modelId, documentId)){
			Q_ASSERT(false);
			return;
		}

		WorkingDocument& document = m_documents[documentId];
		Q_ASSERT(document.undoManagerPtr.IsValid());

		newIsDirty = IsDocumentDirty(document);
		document.isDirty = newIsDirty;

		workspaceIds = GetDocumentWorkspaceIds(documentId);
		docTypeId = document.typeId;
		docName = document.name;
		documentSourceRef = document.documentSourceRef;
		docUndoManagerPtr = document.undoManagerPtr;
	}

	for (const QByteArray& workspaceId : workspaceIds){
		for (IDocumentServiceEventHandler* handlerPtr : GetDocumentServiceEventHandlers()){
			if (handlerPtr != nullptr){
				CDocumentUndoRedoChangedEvent event(
							workspaceId,
							documentId,
							docTypeId,
							docName,
							documentSourceRef,
							newIsDirty,
							*docUndoManagerPtr);
				handlerPtr->ProcessEvent(&event);
			}
		}
	}
}


iprm::IParamsSetUniquePtr CDocumentServiceBase::CreateDocumentSourceParams(const WorkingDocument& /*document*/) const
{
	return iprm::IParamsSetUniquePtr();
}


istd::IChangeableSharedPtr CDocumentServiceBase::CreateObjectFromSourceRef(const QByteArray& /*typeId*/, const QByteArray& /*documentSourceRef*/) const
{
	return istd::IChangeableSharedPtr();
}


imtbase::IUpdateRevisionBase::RevisionState CDocumentServiceBase::GetSourceRevision(const QByteArray& /*documentSourceRef*/) const
{
	return imtbase::IUpdateRevisionBase::RevisionState();
}


QString CDocumentServiceBase::GetDefaultDocumentName(const WorkingDocument& /*document*/) const
{
	return QString();
}


bool CDocumentServiceBase::HasDocumentNameProvider(const QByteArray& /*typeId*/) const
{
	return false;
}


bool CDocumentServiceBase::ValidateDocumentData(
			const WorkingDocument& /*document*/,
			OperationStatus& status,
			QString* errorMessage,
			const imtbase::IOperationContext* /*operationContextPtr*/,
			const QByteArray& /*languageId*/) const
{
	status = OS_OK;
	if (errorMessage != nullptr){
		errorMessage->clear();
	}

	return true;
}


QList<imtdoc::IDocumentServiceEventHandler*> CDocumentServiceBase::GetDocumentServiceEventHandlers() const
{
	QMutexLocker locker(&m_mutex);
	return m_registeredEventHandlers;
}


void CDocumentServiceBase::RegisterEventHandler(IDocumentServiceEventHandler& handler)
{
	QMutexLocker locker(&m_mutex);

	if (!m_registeredEventHandlers.contains(&handler)){
		m_registeredEventHandlers.append(&handler);
	}
}


void CDocumentServiceBase::UnregisterEventHandler(IDocumentServiceEventHandler& handler)
{
	QMutexLocker locker(&m_mutex);

	m_registeredEventHandlers.removeAll(&handler);
}


QString CDocumentServiceBase::GetInvalidDocumentMessage()
{
	return QStringLiteral("Document data is invalid");
}


bool CDocumentServiceBase::IsSingleCopyMode() const
{
	return false;
}


// reimplemented (imod::CMultiModelObserverBase)

void CDocumentServiceBase::OnUpdate(imod::IModel* modelPtr, const istd::IChangeable::ChangeSet& changeSet)
{
	istd::IChangeable* changeablePtr = dynamic_cast<istd::IChangeable*>(modelPtr);

	// Iterate over a copy: event handlers may open or close documents
	const WorkspaceDocumentIdsMap workspaceDocumentIds = m_workspaceDocumentIds;
	for (auto workspaceIt = workspaceDocumentIds.constBegin(); workspaceIt != workspaceDocumentIds.constEnd(); ++workspaceIt){
		const QByteArray& workspaceId = workspaceIt.key();
		for (const QByteArray& documentId : workspaceIt.value()){
			const WorkingDocument* workingDocumentPtr = FindDocument(workspaceId, documentId);
			if (workingDocumentPtr == nullptr || workingDocumentPtr->objectPtr.GetPtr() != changeablePtr){
				continue;
			}

			const WorkingDocument workingDocument = *workingDocumentPtr;
			for (IDocumentServiceEventHandler* handlerPtr : GetDocumentServiceEventHandlers()){
				if (handlerPtr != nullptr){
					CDocumentChangedEvent event(
								workspaceId,
								documentId,
								workingDocument.typeId,
								workingDocument.name,
								workingDocument.documentSourceRef,
								workingDocument.isDirty,
								*changeablePtr,
								changeSet);
					handlerPtr->ProcessEvent(&event);
				}
			}

			if (!IsSingleCopyMode()){
				return;
			}
		}
	}
}


// public methods of the embedded class UndoManagerObserver

CDocumentServiceBase::UndoManagerObserver::UndoManagerObserver(CDocumentServiceBase& parent)
	:m_parent(parent)
{
}


// protected methods of the embedded class UndoManagerObserver

void CDocumentServiceBase::UndoManagerObserver::OnModelChanged(int modelId, const istd::IChangeable::ChangeSet& /*changeSet*/)
{
	m_parent.OnUndoManagerChanged(modelId);
}


} // namespace imtdoc
