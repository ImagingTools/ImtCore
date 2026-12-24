// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QCoreApplication>
#include <QtCore/QMap>
#include <QtCore/QMetaObject>
#include <QtCore/QUuid>
#include <QtCore/QThread>

// STL includes
#include <functional>

// ACF includes
#include <istd/CChangeGroup.h>
#include <istd/CChangeNotifier.h>

// ImtCore includes
#include <imtbase/IIdentifiable.h>
#include <imtbase/IObjectCollection.h>
#include <imtbase/IRevisionController.h>
#include <imtbase/IRevisionStateProvider.h>
#include <imtbase/imtbase.h>
#include <imtdoc/imtdoc.h>
#include <imtdoc/CDocumentServiceBase.h>
#include <imtdoc/CDocumentClosedEvent.h>
#include <imtdoc/CDocumentOpenedEvent.h>
#include <imtdoc/CDocumentRenamedEvent.h>
#include <imtdoc/CDocumentSavedAsEvent.h>
#include <imtdoc/CDocumentSavedEvent.h>


namespace imtdoc
{


/**
	\ingroup imtdoc
	\brief CRTP mixin that adds collection-backed document operations to any \c CDocumentServiceBase-derived class.

	\c TCollectionDocumentServiceWrap layers the open/save/close semantics of
	an \c imtbase::IObjectCollection on top of any class that is derived (directly
	or indirectly) from \c CDocumentServiceBase.  It overrides three Do*Document
	virtual methods and the \c SetDocumentName method:

	The document source reference (\c WorkingDocument::documentSourceRef) of a
	collection document is \c <objectId> or \c <objectId>/<revision>, it is passed
	in \c TaskParams::documentSourceRef for \c TT_OPEN. Validators and name providers get
	the object ID and the revision in the parameters created by \c imtdoc::CreateObjectSourceParams.

	- **DoOpenDocument** — resolves the source reference to a collection object ID, fetches
	  the object data in a background thread, and supports single-copy sharing of
	  data across workspaces.  A \c <objectId>/<revision> source reference
	  opens the object revision through the collection's \c IRevisionController.
	  A revision document is read-only (it can only be closed) and its name has
	  the suffix " (Rev #<revision>)".
	- **DoSaveDocument** — validates the data, then either updates an existing
	  collection element or inserts a new one (creating a copy when the name
	  changes); fires \c CDocumentSavedEvent or \c CDocumentSavedAsEvent.
	- **DoCloseDocument** — removes the document entry and fires
	  \c CDocumentClosedEvent.
	- **SetDocumentName** — renames the object in the collection (for saved
	  documents) and delegates to the base implementation.
	  Read-only documents are neither saved nor renamed.

	Subclasses must implement \c GetCollection() to provide the backing
	collection.

	\tparam Base  A class that is derived (directly or indirectly) from
	              \c CDocumentServiceBase (and therefore from
	              \c IDocumentService).  Typically \c CDocumentServiceCompBase
	              for ACF-wired components.

	\note The backward-compatibility typedef
	      \code
	      typedef TCollectionDocumentServiceWrap<CDocumentServiceBase> CCollectionDocumentServiceBase;
	      \endcode
	      is provided so that existing code using the old name continues to
	      compile.
*/
template<class Base>
class TCollectionDocumentServiceWrap : public Base
{
public:
	typedef typename Base::WorkingDocument WorkingDocument;
	typedef typename Base::WorkingDocumentMap WorkingDocumentMap;
	typedef QPair<QByteArray, QByteArray> WorkspaceDocumentPair;
	typedef QList<WorkspaceDocumentPair> WorkspaceDocumentPairList;

	using TaskResult = typename Base::TaskResult;
	using TaskParams = typename Base::TaskParams;
	using OperationStatus = typename Base::OperationStatus;
	using DocumentList = typename Base::DocumentList;
	using DocumentListItem = typename Base::DocumentListItem;

	// reimplemented (imtdoc::CDocumentServiceBase)
	virtual void DoOpenDocument(const QByteArray& taskId, const TaskParams& params) override;
	virtual void DoSaveDocument(const QByteArray& taskId, const TaskParams& params) override;
	virtual void DoCloseDocument(const QByteArray& taskId, const TaskParams& params) override;

	virtual iprm::IParamsSetUniquePtr CreateDocumentSourceParams(const WorkingDocument& document) const override;
	virtual istd::IChangeableSharedPtr CreateObjectFromSourceRef(const QByteArray& typeId, const QByteArray& documentSourceRef) const override;
	virtual imtbase::IUpdateRevisionBase::RevisionState GetSourceRevision(const QByteArray& documentSourceRef) const override;

	// reimplemented (imtdoc::IDocumentService)
	virtual OperationStatus SetDocumentName(const QByteArray& workspaceId, const QByteArray& documentId, const QString& documentName) override;

protected:
	/**
		\brief Return the backing object collection.

		Must be implemented by concrete subclasses to provide access to the
		\c IObjectCollection that stores documents.

		\return  Non-null pointer to the collection, or \c nullptr when the
		         collection is not yet available (tasks will fail gracefully).
	*/
	virtual imtbase::IObjectCollection* GetCollection() const = 0;

	/**
		Returns the (workspaceId, documentId) pairs of all opened documents backed by the collection object \a objectId.
		\note \c m_mutex must be locked by the caller.
	*/
	WorkspaceDocumentPairList FindDocumentsByObjectId(const QByteArray& objectId) const;

	/**
		Returns the (workspaceId, documentId) pairs of all opened documents with the source reference
		\a documentSourceRef (the same collection object and the same revision).
		\note \c m_mutex must be locked by the caller.
	*/
	WorkspaceDocumentPairList FindDocumentsBySourceRef(const QByteArray& documentSourceRef) const;

	/**
		Returns the name of the document with the source reference \a documentSourceRef:
		\a name with the suffix " (Rev #<revision>)" for a document opened from an object revision.
	*/
	static QString GetSourceRefDocumentName(const QString& name, const QByteArray& documentSourceRef);

	/**
		Must be called after the object \a objectId was changed in the collection. The opened documents of the object
		without unsaved changes are updated later in the main thread, when the write is finished. A document with
		unsaved changes is kept, but it can not be saved any more: this would undo the change of the object.
		Can be called from any thread.
	*/
	void OnCollectionObjectChanged(const QByteArray& objectId);

private:
	/**
		Returns the IDs of the opened documents of the object \a objectId that can follow a change of the object:
		editable, loaded, without unsaved changes and not opened from a revision.
		\note \c m_mutex must be locked by the caller.
	*/
	QByteArrayList FindUnchangedDocuments(const QByteArray& objectId) const;
	void UpdateUnchangedDocuments(const QByteArray& objectId);
	void OnDeferredDocumentDataLoaded(
				const std::weak_ptr<std::atomic<bool>>& aliveGuard,
				const QByteArray& workspaceId,
				const QByteArray& documentId);
	void ClearReservedOpen(const QByteArray& workspaceId, const QByteArray& documentId);
	void OnOpenDocumentThreadStarted(
				const std::weak_ptr<std::atomic<bool>>& aliveGuard,
				const QByteArray& objectId,
				int revision,
				const QByteArray& workspaceId,
				const QByteArray& documentId,
				QObject* worker);
	void OnOpenDocumentThreadFinished(
				const std::weak_ptr<std::atomic<bool>>& aliveGuard,
				const QByteArray& objectId,
				const QByteArray& workspaceId,
				const QByteArray& documentId);

};


// ─── Inline implementations ────────────────────────────────────────────────


template<class Base>
inline typename TCollectionDocumentServiceWrap<Base>::WorkspaceDocumentPairList TCollectionDocumentServiceWrap<Base>::FindDocumentsByObjectId(
			const QByteArray& objectId) const
{
	WorkspaceDocumentPairList result;

	for (auto workspaceIt = this->m_workspaceDocumentIds.constBegin(); workspaceIt != this->m_workspaceDocumentIds.constEnd(); ++workspaceIt){
		for (const QByteArray& documentId : workspaceIt.value()){
			auto documentIt = this->m_documents.constFind(documentId);
			if (documentIt != this->m_documents.constEnd() && imtdoc::SourceRefToObjectId(documentIt.value().documentSourceRef) == objectId){
				result.append(qMakePair(workspaceIt.key(), documentId));
			}
		}
	}

	return result;
}


template<class Base>
inline typename TCollectionDocumentServiceWrap<Base>::WorkspaceDocumentPairList TCollectionDocumentServiceWrap<Base>::FindDocumentsBySourceRef(
			const QByteArray& documentSourceRef) const
{
	WorkspaceDocumentPairList result;

	for (auto workspaceIt = this->m_workspaceDocumentIds.constBegin(); workspaceIt != this->m_workspaceDocumentIds.constEnd(); ++workspaceIt){
		for (const QByteArray& documentId : workspaceIt.value()){
			auto documentIt = this->m_documents.constFind(documentId);
			if (documentIt != this->m_documents.constEnd() && documentIt.value().documentSourceRef == documentSourceRef){
				result.append(qMakePair(workspaceIt.key(), documentId));
			}
		}
	}

	return result;
}


template<class Base>
inline void TCollectionDocumentServiceWrap<Base>::OnCollectionObjectChanged(const QByteArray& objectId)
{
	{
		QMutexLocker locker(&this->m_mutex);
		if (this->FindDocumentsByObjectId(objectId).isEmpty()){
			return;
		}
	}

	// The change is notified while the object is being written, so the documents are updated after it
	std::weak_ptr<std::atomic<bool>> aliveGuard(this->m_isAlive);
	QMetaObject::invokeMethod(
				QCoreApplication::instance(),
				[this, aliveGuard, objectId](){
					auto isAlive = aliveGuard.lock();
					if (!isAlive || !isAlive->load()){
						return;
					}

					this->UpdateUnchangedDocuments(objectId);
				},
				Qt::QueuedConnection);
}


template<class Base>
inline QByteArrayList TCollectionDocumentServiceWrap<Base>::FindUnchangedDocuments(const QByteArray& objectId) const
{
	QByteArrayList result;

	for (auto documentIt = this->m_documents.constBegin(); documentIt != this->m_documents.constEnd(); ++documentIt){
		const WorkingDocument& document = documentIt.value();
		if (!document.isDirty
					&& !document.isLoading
					&& !document.isReadOnly
					&& document.documentSourceRef == imtdoc::ObjectIdToSourceRef(objectId)){
			result.append(documentIt.key());
		}
	}

	return result;
}


template<class Base>
inline void TCollectionDocumentServiceWrap<Base>::UpdateUnchangedDocuments(const QByteArray& objectId)
{
	{
		QMutexLocker locker(&this->m_mutex);
		if (this->FindUnchangedDocuments(objectId).isEmpty()){
			return;
		}
	}

	// Read before the data: a write in between makes the document outdated and is notified again
	const imtbase::IUpdateRevisionBase::RevisionState sourceRevision = GetSourceRevision(imtdoc::ObjectIdToSourceRef(objectId));
	if (sourceRevision.IsValid() && !sourceRevision.isCurrentActive){
		return;
	}

	imtbase::IObjectCollection::DataPtr objectDataPtr;

	QMutexLocker locker(&this->m_mutex);
	for (const QByteArray& documentId : this->FindUnchangedDocuments(objectId)){
		if (sourceRevision.IsValid() && this->m_documents[documentId].sourceRevision == sourceRevision){
			continue;
		}

		if (!objectDataPtr.IsValid()){
			locker.unlock();

			imtbase::IObjectCollection* collectionPtr = GetCollection();
			if (collectionPtr == nullptr || !collectionPtr->GetObjectData(objectId, objectDataPtr) || !objectDataPtr.IsValid()){
				return;
			}

			locker.relock();
		}

		// The document could be changed or closed while the object was read
		auto documentIt = this->m_documents.find(documentId);
		if (documentIt == this->m_documents.end() || documentIt.value().isDirty){
			continue;
		}

		WorkingDocument& document = documentIt.value();

		// Without revisions only the data tells whether the document is outdated
		if (!sourceRevision.IsValid()
					&& ((document.objectPtr->GetSupportedOperations() & istd::IChangeable::SO_COMPARE) == 0
						|| document.objectPtr->IsEqual(*objectDataPtr))){
			continue;
		}

		istd::CChangeNotifier notifier(this);

		if (!document.objectPtr->CopyFrom(*objectDataPtr)){
			continue;
		}

		// The document shows what is stored: there is nothing to save, and Undo must not bring the old state back
		document.undoManagerPtr->ResetUndo();
		document.undoManagerPtr->StoreDocumentState();
		document.isDirty = false;
		document.sourceRevision = sourceRevision;
	}
}


template<class Base>
inline void TCollectionDocumentServiceWrap<Base>::OnDeferredDocumentDataLoaded(
			const std::weak_ptr<std::atomic<bool>>& aliveGuard,
			const QByteArray& workspaceId,
			const QByteArray& documentId)
{
	auto isAlive = aliveGuard.lock();
	if (!isAlive || !isAlive->load()){
		return;
	}

	this->OnDocumentDataLoaded(workspaceId, documentId);
}


template<class Base>
inline void TCollectionDocumentServiceWrap<Base>::ClearReservedOpen(
			const QByteArray& workspaceId,
			const QByteArray& documentId)
{
	QMutexLocker locker(&this->m_mutex);
	this->RemoveDocument(workspaceId, documentId);
}


template<class Base>
inline void TCollectionDocumentServiceWrap<Base>::OnOpenDocumentThreadStarted(
			const std::weak_ptr<std::atomic<bool>>& aliveGuard,
			const QByteArray& objectId,
			int revision,
			const QByteArray& workspaceId,
			const QByteArray& documentId,
			QObject* worker)
{
	auto isAlive = aliveGuard.lock();
	if (!isAlive || !isAlive->load()){
		worker->deleteLater();
		return;
	}

	imtbase::IObjectCollection* collPtr = GetCollection();
	imtbase::IObjectCollection::DataPtr dataPtr;
	imtbase::IUpdateRevisionBase::RevisionState sourceRevision;
	bool success = false;
	if (collPtr != nullptr){
		if (revision < 0){
			// Read before the data: a write in between is then found when the document is saved
			sourceRevision = GetSourceRevision(imtdoc::ObjectIdToSourceRef(objectId));
			success = collPtr->GetObjectData(objectId, dataPtr);
		}
		else{
			const imtbase::IRevisionController* revisionControllerPtr = collPtr->GetRevisionController();
			idoc::MetaInfoPtr metaInfoPtr;
			success = (revisionControllerPtr != nullptr)
						&& revisionControllerPtr->GetRevisionData(*collPtr, objectId, revision, dataPtr, metaInfoPtr);
		}
	}
	isAlive = aliveGuard.lock();
	if (!isAlive || !isAlive->load()){
		worker->deleteLater();
		return;
	}

	{
		istd::CChangeNotifier notifier(this);
		QMutexLocker locker(&this->m_mutex);

		auto documentIt = this->m_documents.find(documentId);
		if (documentIt != this->m_documents.end()){
			if (success && dataPtr.IsValid()){
				documentIt.value().objectPtr = dataPtr;
				documentIt.value().sourceRevision = sourceRevision;
			}
			else{
				documentIt.value().isLoading = false;

				// Loading failed: close the document for every workspace holding it
				for (const QByteArray& documentWorkspaceId : this->GetDocumentWorkspaceIds(documentId)){
					this->CloseDocumentInternal(documentWorkspaceId, documentId);
				}
			}
		}
	}

	worker->deleteLater();
}


template<class Base>
inline void TCollectionDocumentServiceWrap<Base>::OnOpenDocumentThreadFinished(
			const std::weak_ptr<std::atomic<bool>>& aliveGuard,
			const QByteArray& /*objectId*/,
			const QByteArray& workspaceId,
			const QByteArray& documentId)
{
	auto isAlive = aliveGuard.lock();
	if (!isAlive || !isAlive->load()){
		return;
	}

	QByteArrayList workspaceIdsToNotify;

	{
		istd::CChangeNotifier notifier(this);
		QMutexLocker locker(&this->m_mutex);

		auto documentIt = this->m_documents.find(documentId);
		if (documentIt != this->m_documents.end() && documentIt.value().objectPtr.IsValid() && documentIt.value().isLoading){
			this->InitializeDocumentObservers(documentIt.value(), workspaceId, documentId);
			workspaceIdsToNotify = this->GetDocumentWorkspaceIds(documentId);
		}
	}

	// OnDocumentDataLoaded sets isLoading=false
	for (const QByteArray& notifyWorkspaceId : workspaceIdsToNotify){
		this->OnDocumentDataLoaded(notifyWorkspaceId, documentId);
	}

	if (workspaceIdsToNotify.isEmpty()){
		return;
	}

	// A document stored without a name shows the one its type derives from the content; opening does not write it
	QByteArray typeId;
	QString documentName;
	QByteArray documentSourceRef;
	bool isDirty = false;
	{
		QMutexLocker locker(&this->m_mutex);
		auto documentIt = this->m_documents.find(documentId);
		if (documentIt == this->m_documents.end()){
			return;
		}

		WorkingDocument& document = documentIt.value();
		if (!document.name.isEmpty() || !document.objectPtr.IsValid() || !this->HasDocumentNameProvider(document.typeId)){
			return;
		}

		documentName = this->GetDefaultDocumentName(document);
		if (documentName.isEmpty()){
			return;
		}

		documentName = GetSourceRefDocumentName(documentName, document.documentSourceRef);
		document.name = documentName;
		typeId = document.typeId;
		documentSourceRef = document.documentSourceRef;
		isDirty = document.isDirty;
		workspaceIdsToNotify = this->GetDocumentWorkspaceIds(documentId);
	}

	for (const QByteArray& notifyWorkspaceId : workspaceIdsToNotify){
		for (IDocumentServiceEventHandler* handlerPtr : this->GetDocumentServiceEventHandlers()){
			if (handlerPtr != nullptr){
				CDocumentRenamedEvent event(notifyWorkspaceId, documentId, typeId, documentName, documentSourceRef, isDirty);
				handlerPtr->ProcessEvent(&event);
			}
		}
	}
}


template<class Base>
inline void TCollectionDocumentServiceWrap<Base>::DoOpenDocument(
			const QByteArray& taskId,
			const TaskParams& params)
{
	const QByteArray& workspaceId = params.workspaceId;
	const QByteArray& documentSourceRef = params.documentSourceRef;

	const QByteArray objectId = imtdoc::SourceRefToObjectId(documentSourceRef);
	if (objectId.isEmpty()){
		this->CompleteTask(taskId, TaskResult{IDocumentService::OS_FAILED, QByteArray(), QStringLiteral("Invalid document source reference")});
		return;
	}

	const int revision = imtdoc::SourceRefToRevision(documentSourceRef);
	QByteArray documentId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);

	QByteArray sharedDocumentId;
	QByteArray sharedTypeId;
	QString sharedName;
	bool sharedIsDirty = false;
	bool sharedIsLoading = false;

	// Single-instance constraints (per workspace/object revision):
	// - opening in single-instance mode is forbidden when the object is already open;
	// - opening without single-instance mode is forbidden when the object is already
	//   open in single-instance mode.
	{
		QMutexLocker locker(&this->m_mutex);
		for (const QByteArray& workspaceDocumentId : this->GetWorkspaceDocumentIds(workspaceId)){
			const WorkingDocument* workspaceDocPtr = this->FindDocument(workspaceId, workspaceDocumentId);
			if (workspaceDocPtr == nullptr || workspaceDocPtr->documentSourceRef != documentSourceRef){
				continue;
			}

			if (params.singleDocumentInstance){
				locker.unlock();
				this->CompleteTask(taskId, TaskResult{IDocumentService::OS_FAILED, QByteArray(), QStringLiteral("Document is already open")});
				return;
			}

			if (workspaceDocPtr->singleDocumentInstance){
				locker.unlock();
				this->CompleteTask(taskId, TaskResult{IDocumentService::OS_FAILED, QByteArray(), QStringLiteral("Document is already open in single-instance mode")});
				return;
			}
		}

		// Single-copy mode: an object revision already opened by any workspace is represented by one document
		if (this->IsSingleCopyMode()){
			const WorkspaceDocumentPairList openedDocuments = this->FindDocumentsBySourceRef(documentSourceRef);
			if (!openedDocuments.isEmpty()){
				sharedDocumentId = openedDocuments.first().second;

				const WorkingDocument& sharedDoc = this->InsertDocument(workspaceId, sharedDocumentId);
				sharedTypeId = sharedDoc.typeId;
				sharedName = sharedDoc.name;
				sharedIsDirty = sharedDoc.isDirty;
				sharedIsLoading = sharedDoc.isLoading;
			}
		}

		if (sharedDocumentId.isEmpty()){
			WorkingDocument& reservedDoc = this->InsertDocument(workspaceId, documentId);
			reservedDoc.documentSourceRef = documentSourceRef;
			reservedDoc.isLoading = true;
			reservedDoc.singleDocumentInstance = params.singleDocumentInstance;
			reservedDoc.isReadOnly = revision >= 0;
		}
	}

	if (!sharedDocumentId.isEmpty()){
		istd::CChangeNotifier notifier(this);

		for (IDocumentServiceEventHandler* handlerPtr : this->GetDocumentServiceEventHandlers()){
			if (handlerPtr != nullptr){
				CDocumentOpenedEvent event(
							workspaceId,
							sharedDocumentId,
							sharedTypeId,
							sharedName,
							documentSourceRef,
							sharedIsDirty);
				handlerPtr->ProcessEvent(&event);
			}
		}

		if (!sharedIsLoading){
			// Defer the notification to ensure the mutation response is sent
			// to the client before the subscription notification arrives.
			// Use invokeMethod (not QTimer::singleShot(..., qApp, ...)): singleShot
			// creates a QObject parented to qApp; from a worker thread that logs
			// "Cannot create children for a parent that is in a different thread".
			std::weak_ptr<std::atomic<bool>> deferredAliveGuard(this->m_isAlive);
			QMetaObject::invokeMethod(
						QCoreApplication::instance(),
						std::bind(
									&TCollectionDocumentServiceWrap<Base>::OnDeferredDocumentDataLoaded,
									this,
									deferredAliveGuard,
									workspaceId,
									sharedDocumentId),
						Qt::QueuedConnection);
		}

		this->CompleteTask(taskId, TaskResult{IDocumentService::OS_OK, sharedDocumentId, QString()});
		return;
	}

	imtbase::IObjectCollection* collectionPtr = GetCollection();
	if (collectionPtr == nullptr){
		this->ClearReservedOpen(workspaceId, documentId);
		this->CompleteTask(taskId, TaskResult{IDocumentService::OS_FAILED, QByteArray(), QStringLiteral("No collection available")});
		return;
	}

	if (revision >= 0 && collectionPtr->GetRevisionController() == nullptr){
		this->ClearReservedOpen(workspaceId, documentId);
		this->CompleteTask(taskId, TaskResult{IDocumentService::OS_FAILED, QByteArray(), QStringLiteral("Object revisions are not supported by the collection")});
		return;
	}

	QByteArray objectTypeId = collectionPtr->GetObjectTypeId(objectId);

	if (objectTypeId.isEmpty()){
		this->ClearReservedOpen(workspaceId, documentId);
		this->CompleteTask(taskId, TaskResult{IDocumentService::OS_FAILED, QByteArray(), QStringLiteral("Unknown object type")});
		return;
	}

	idoc::IUndoManagerSharedPtr undoManagerPtr;
	undoManagerPtr.FromUnique(std::move(this->CreateUndoManager()));
	if (!undoManagerPtr.IsValid()){
		this->ClearReservedOpen(workspaceId, documentId);
		this->CompleteTask(taskId, TaskResult{IDocumentService::OS_FAILED, QByteArray(), QStringLiteral("Failed to create undo manager")});
		return;
	}

	QString documentName = collectionPtr->GetElementInfo(objectId, imtbase::ICollectionInfo::EIT_NAME).toString();

	// A document without a name gets it from the name provider after loading
	if (!documentName.isEmpty() || !this->HasDocumentNameProvider(objectTypeId)){
		documentName = GetSourceRefDocumentName(documentName, documentSourceRef);
	}

	istd::CChangeNotifier notifier(this);

	{
		QMutexLocker locker(&this->m_mutex);
		WorkingDocument& doc = this->InsertDocument(workspaceId, documentId);
		doc.typeId = objectTypeId;
		doc.documentSourceRef = documentSourceRef;
		doc.name = documentName;
		doc.undoManagerPtr = undoManagerPtr;
		doc.isDirty = false;
		doc.isLoading = true;
		doc.singleDocumentInstance = params.singleDocumentInstance;

		// An object revision can only be viewed
		doc.isReadOnly = revision >= 0;
	}

	for (IDocumentServiceEventHandler* handlerPtr : this->GetDocumentServiceEventHandlers()){
		if (handlerPtr != nullptr){
			CDocumentOpenedEvent event(
						workspaceId,
						documentId,
						objectTypeId,
						documentName,
						documentSourceRef,
						false);
			handlerPtr->ProcessEvent(&event);
		}
	}

	// Opening is complete once the document is registered.  Loading continues
	// asynchronously and is reported through CDocumentDataLoadedEvent.
	this->CompleteTask(taskId, TaskResult{IDocumentService::OS_OK, documentId, QString()});

	// Load document data asynchronously in a separate thread
	QThread* thread = new QThread();
	QObject* worker = new QObject();
	worker->moveToThread(thread);
	{
		QMutexLocker locker(&this->m_workerThreadsMutex);
		this->m_workerThreads.append(QPointer<QThread>(thread));
	}

	std::weak_ptr<std::atomic<bool>> aliveGuard(this->m_isAlive);
	QObject::connect(
		thread,
		&QThread::started,
		worker,
		[this, aliveGuard, objectId, revision, workspaceId, documentId, worker](){
			auto isAlive = aliveGuard.lock();
			if (!isAlive || !isAlive->load()){
				worker->deleteLater();
				return;
			}

			this->OnOpenDocumentThreadStarted(
						aliveGuard,
						objectId,
						revision,
						workspaceId,
						documentId,
						worker);
		});

	// Initialize observers and fire events in the main thread after background work completes
	QObject::connect(
		thread,
		&QThread::finished,
		QCoreApplication::instance(),
		[this, aliveGuard, objectId, workspaceId, documentId](){
			auto isAlive = aliveGuard.lock();
			if (!isAlive || !isAlive->load()){
				return;
			}

			this->OnOpenDocumentThreadFinished(
						aliveGuard,
						objectId,
						workspaceId,
						documentId);
		});

	QObject::connect(worker, &QObject::destroyed, thread, &QThread::quit, Qt::DirectConnection);
	QObject::connect(thread, &QThread::finished, thread, &QObject::deleteLater);

	thread->start();
}


template<class Base>
inline iprm::IParamsSetUniquePtr TCollectionDocumentServiceWrap<Base>::CreateDocumentSourceParams(const WorkingDocument& document) const
{
	return imtdoc::CreateObjectSourceParams(
				imtdoc::SourceRefToObjectId(document.documentSourceRef),
				imtdoc::SourceRefToRevision(document.documentSourceRef));
}


template<class Base>
inline istd::IChangeableSharedPtr TCollectionDocumentServiceWrap<Base>::CreateObjectFromSourceRef(
			const QByteArray& /*typeId*/,
			const QByteArray& documentSourceRef) const
{
	istd::IChangeableSharedPtr retVal;

	const QByteArray objectId = imtdoc::SourceRefToObjectId(documentSourceRef);
	imtbase::IObjectCollection* collectionPtr = GetCollection();
	if (objectId.isEmpty() || collectionPtr == nullptr){
		return retVal;
	}

	const int revision = imtdoc::SourceRefToRevision(documentSourceRef);
	if (revision < 0){
		if (!collectionPtr->GetObjectData(objectId, retVal)){
			retVal.Reset();
		}

		return retVal;
	}

	const imtbase::IRevisionController* revisionControllerPtr = collectionPtr->GetRevisionController();
	idoc::MetaInfoPtr metaInfoPtr;
	if (revisionControllerPtr == nullptr || !revisionControllerPtr->GetRevisionData(*collectionPtr, objectId, revision, retVal, metaInfoPtr)){
		retVal.Reset();
	}

	return retVal;
}


template<class Base>
inline imtbase::IUpdateRevisionBase::RevisionState TCollectionDocumentServiceWrap<Base>::GetSourceRevision(const QByteArray& documentSourceRef) const
{
	imtbase::IUpdateRevisionBase::RevisionState retVal;

	const QByteArray objectId = imtdoc::SourceRefToObjectId(documentSourceRef);
	const auto* providerPtr = dynamic_cast<const imtbase::IRevisionStateProvider*>(GetCollection());
	if (objectId.isEmpty() || imtdoc::SourceRefToRevision(documentSourceRef) >= 0 || providerPtr == nullptr){
		return retVal;
	}

	if (!providerPtr->GetRevisionState(objectId, retVal)){
		return imtbase::IUpdateRevisionBase::RevisionState();
	}

	return retVal;
}


template<class Base>
inline QString TCollectionDocumentServiceWrap<Base>::GetSourceRefDocumentName(const QString& name, const QByteArray& documentSourceRef)
{
	const int revision = imtdoc::SourceRefToRevision(documentSourceRef);
	if (revision < 0){
		return name;
	}

	return QStringLiteral("%1 (Rev #%2)").arg(name).arg(revision).trimmed();
}


template<class Base>
inline typename TCollectionDocumentServiceWrap<Base>::OperationStatus
TCollectionDocumentServiceWrap<Base>::SetDocumentName(
			const QByteArray& workspaceId,
			const QByteArray& documentId,
			const QString& documentName)
{
	QByteArray objectId;

	{
		QMutexLocker locker(&this->m_mutex);

		OperationStatus validationStatus;
		if (!this->ValidateInputParams(workspaceId, documentId, validationStatus)){
			return validationStatus;
		}

		const WorkingDocument& workingDocument = this->m_documents[documentId];
		if (workingDocument.isReadOnly){
			return IDocumentService::OS_FAILED;
		}

		if (workingDocument.name == documentName){
			return IDocumentService::OS_OK;
		}

		objectId = imtdoc::SourceRefToObjectId(workingDocument.documentSourceRef);
	}

	if (!objectId.isEmpty()){
		imtbase::IObjectCollection* collectionPtr = GetCollection();
		if (collectionPtr == nullptr){
			return IDocumentService::OS_FAILED;
		}

		if (!collectionPtr->SetElementName(objectId, documentName)){
			return IDocumentService::OS_FAILED;
		}
	}

	return Base::SetDocumentName(workspaceId, documentId, documentName);
}


template<class Base>
inline void TCollectionDocumentServiceWrap<Base>::DoSaveDocument(
			const QByteArray& taskId,
			const TaskParams& params)
{
	const QByteArray& workspaceId = params.workspaceId;
	const QByteArray& documentId = params.documentId;
	const QString& documentName = params.documentName;

	imtbase::IObjectCollection* collectionPtr = GetCollection();
	if (collectionPtr == nullptr){
		this->CompleteTask(taskId, TaskResult{IDocumentService::OS_FAILED, documentId, QStringLiteral("No collection available")});
		return;
	}

	QMutexLocker locker(&this->m_mutex);

	OperationStatus validationStatus = IDocumentService::OS_OK;
	if (!this->ValidateInputParams(workspaceId, documentId, validationStatus)){
		this->CompleteTask(taskId, TaskResult{validationStatus, documentId, QString()});
		return;
	}

	WorkingDocument* workingDocumentPtr = &this->m_documents[documentId];

	if (workingDocumentPtr->isLoading){
		this->CompleteTask(taskId, TaskResult{IDocumentService::OS_FAILED, documentId, QStringLiteral("Document is still loading")});
		return;
	}

	if (workingDocumentPtr->isReadOnly){
		this->CompleteTask(taskId, TaskResult{IDocumentService::OS_FAILED, documentId, QStringLiteral("Document is read-only")});
		return;
	}

	istd::IChangeableSharedPtr documentSnapshotPtr = this->CreateObject(workingDocumentPtr->typeId);
	if (!documentSnapshotPtr.IsValid()){
		this->CompleteTask(taskId, TaskResult{IDocumentService::OS_FAILED, documentId, QStringLiteral("Failed to create snapshot")});
		return;
	}

	if (!documentSnapshotPtr->CopyFrom(*workingDocumentPtr->objectPtr)){
		this->CompleteTask(taskId, TaskResult{IDocumentService::OS_FAILED, documentId, QStringLiteral("Failed to copy document data")});
		return;
	}

	WorkingDocument workingDocumentSnapshot = *workingDocumentPtr;
	workingDocumentSnapshot.objectPtr = documentSnapshotPtr;

	QString validationMessage;
	if (!this->ValidateDocumentData(workingDocumentSnapshot, validationStatus, &validationMessage, params.operationContextPtr, params.languageId)){
		QString msg = validationMessage.isEmpty() ? this->GetInvalidDocumentMessage() : validationMessage;
		this->CompleteTask(taskId, TaskResult{validationStatus, documentId, msg});
		return;
	}

	istd::CChangeGroup changeGroup(collectionPtr);

	QString resultDocumentName = documentName;
	const QByteArray currentObjectId = imtdoc::SourceRefToObjectId(workingDocumentPtr->documentSourceRef);
	if (!currentObjectId.isEmpty()){
		// Create copy of the object
		if (!resultDocumentName.isEmpty() && workingDocumentPtr->name != resultDocumentName){
			QByteArray newObjectId = collectionPtr->InsertNewObject(
						workingDocumentPtr->typeId,
						resultDocumentName,
						"",
						documentSnapshotPtr.GetPtr(),
						QByteArray(),
						nullptr,
						nullptr,
						params.operationContextPtr);

			if (newObjectId.isEmpty()){
				this->CompleteTask(taskId, TaskResult{IDocumentService::OS_FAILED, documentId, imtbase::GetWriteFailureMessage(*collectionPtr, QStringLiteral("Failed to insert copy"))});
				return;
			}

			if (this->HasDocumentNameProvider(workingDocumentPtr->typeId)){
				resultDocumentName = this->GetDefaultDocumentName(*workingDocumentPtr);
				collectionPtr->SetElementName(newObjectId, resultDocumentName);
			}

			// Prepare notification with expected new state
			QByteArray savedTypeId = workingDocumentPtr->typeId;
			QByteArrayList workspaceIds;

			workingDocumentPtr = this->FindDocument(workspaceId, documentId);
			if (workingDocumentPtr != nullptr){
				istd::CChangeNotifier notifier(this);

				// The document is now backed by the new object for every workspace holding it,
				// so GetOpenedDocumentList() must report its source reference
				workingDocumentPtr->documentSourceRef = imtdoc::ObjectIdToSourceRef(newObjectId);
				workingDocumentPtr->sourceRevision = GetSourceRevision(workingDocumentPtr->documentSourceRef);
				workingDocumentPtr->name = resultDocumentName;
				workingDocumentPtr->isDirty = false;
				workingDocumentPtr->undoManagerPtr->StoreDocumentState();

				workspaceIds = this->GetDocumentWorkspaceIds(documentId);
			}

			locker.unlock();

			for (const QByteArray& documentWorkspaceId : workspaceIds){
				for (IDocumentServiceEventHandler* handlerPtr : this->GetDocumentServiceEventHandlers()){
					if (handlerPtr != nullptr){
						CDocumentSavedAsEvent event(
									documentWorkspaceId,
									documentId,
									savedTypeId,
									resultDocumentName,
									imtdoc::ObjectIdToSourceRef(newObjectId),
									false);
						handlerPtr->ProcessEvent(&event);
					}
				}
			}

			this->CompleteTask(taskId, TaskResult{IDocumentService::OS_OK, documentId, QString()});
			return;
		}

		// The document was read before the last change of the object: saving it would undo this change
		if (workingDocumentPtr->sourceRevision.IsValid()){
			const imtbase::IUpdateRevisionBase::RevisionState storedRevision = GetSourceRevision(workingDocumentPtr->documentSourceRef);
			if (workingDocumentPtr->sourceRevision != storedRevision){
				const QString message = storedRevision.isCurrentActive
							? QStringLiteral("The document was changed in the meantime, for example by another user. Close it without saving, open it again and repeat your changes.")
							: QStringLiteral("The document was removed in the meantime, for example by another user. Your changes can not be saved.");
				this->CompleteTask(taskId, TaskResult{IDocumentService::OS_FAILED, documentId, message});
				return;
			}
		}

		// Update object
		bool res = collectionPtr->SetObjectData(currentObjectId, *documentSnapshotPtr, istd::IChangeable::CM_WITHOUT_REFS, params.operationContextPtr);

		if (res){
			QString updatedName;
			if (this->HasDocumentNameProvider(workingDocumentPtr->typeId)){
				updatedName = this->GetDefaultDocumentName(*workingDocumentPtr);
				collectionPtr->SetElementName(currentObjectId, updatedName);
			}

			workingDocumentPtr->undoManagerPtr->StoreDocumentState();

			istd::CChangeNotifier notifier(this);

			// The revision written here and not the one that is stored now: another user can have replaced it already
			if (workingDocumentPtr->sourceRevision.IsValid()){
				++workingDocumentPtr->sourceRevision.lastRevision;
				workingDocumentPtr->sourceRevision.currentRevision = workingDocumentPtr->sourceRevision.lastRevision;
			}

			if (!updatedName.isEmpty()){
				workingDocumentPtr->name = updatedName;
			}
			workingDocumentPtr->isDirty = false;

			QByteArray savedTypeId = workingDocumentPtr->typeId;
			QByteArray savedSourceRef = workingDocumentPtr->documentSourceRef;
			QString newName = workingDocumentPtr->name;
			QByteArrayList workspaceIds = this->GetDocumentWorkspaceIds(documentId);

			locker.unlock();

			// Notify every workspace holding the document
			for (const QByteArray& documentWorkspaceId : workspaceIds){
				for (IDocumentServiceEventHandler* handlerPtr : this->GetDocumentServiceEventHandlers()){
					if (handlerPtr != nullptr){
						CDocumentSavedEvent event(
									documentWorkspaceId,
									documentId,
									savedTypeId,
									newName,
									savedSourceRef,
									false);
						event.SetSavedDocumentData(documentSnapshotPtr);
						handlerPtr->ProcessEvent(&event);
					}
				}
			}

			locker.relock();
		}

		this->CompleteTask(taskId, TaskResult{res ? IDocumentService::OS_OK : IDocumentService::OS_FAILED, documentId, res ? QString() : imtbase::GetWriteFailureMessage(*collectionPtr, QStringLiteral("Failed to update object data"))});
		return;
	}

	// Create new object
	// The ID the creation of the document asked for, kept with the document itself
	QByteArray proposedElementId = workingDocumentPtr->proposedSourceDocumentId;
	workingDocumentPtr->proposedSourceDocumentId.clear();
	if (proposedElementId.isEmpty()){
		// The editor knows the new document under its own UUID: the object gets the same ID
		const imtbase::IIdentifiable* identifiablePtr = dynamic_cast<const imtbase::IIdentifiable*>(documentSnapshotPtr.GetPtr());
		if (identifiablePtr != nullptr && !QUuid(QString::fromUtf8(identifiablePtr->GetObjectUuid())).isNull()){
			proposedElementId = identifiablePtr->GetObjectUuid();
		}
	}

	const QByteArray savedObjectId = collectionPtr->InsertNewObject(
				workingDocumentPtr->typeId,
				resultDocumentName,
				"",
				documentSnapshotPtr.GetPtr(),
				proposedElementId,
				nullptr,
				nullptr,
				params.operationContextPtr);

	if (!savedObjectId.isEmpty()){
		// A new document had no source; it is now backed by the inserted object
		workingDocumentPtr->documentSourceRef = imtdoc::ObjectIdToSourceRef(savedObjectId);
	}

	if (this->HasDocumentNameProvider(workingDocumentPtr->typeId)){
		resultDocumentName = this->GetDefaultDocumentName(*workingDocumentPtr);
		collectionPtr->SetElementName(savedObjectId, resultDocumentName);
	}

	if (!savedObjectId.isEmpty()){
		QByteArray savedTypeId = workingDocumentPtr->typeId;

		workingDocumentPtr = this->FindDocument(workspaceId, documentId);
		if (workingDocumentPtr != nullptr){
			istd::CChangeNotifier notifier(this);

			workingDocumentPtr->name = resultDocumentName;
			workingDocumentPtr->isDirty = false;
			workingDocumentPtr->sourceRevision = GetSourceRevision(workingDocumentPtr->documentSourceRef);
			workingDocumentPtr->undoManagerPtr->StoreDocumentState();
		}

		locker.unlock();

		for (IDocumentServiceEventHandler* handlerPtr : this->GetDocumentServiceEventHandlers()){
			if (handlerPtr != nullptr){
				CDocumentSavedEvent event(
							workspaceId,
							documentId,
							savedTypeId,
							resultDocumentName,
							imtdoc::ObjectIdToSourceRef(savedObjectId),
							false);
				event.SetSavedDocumentData(documentSnapshotPtr);
				handlerPtr->ProcessEvent(&event);
			}
		}

		locker.relock();
	}

	OperationStatus saveStatus = savedObjectId.isEmpty() ? IDocumentService::OS_FAILED : IDocumentService::OS_OK;
	this->CompleteTask(taskId, TaskResult{saveStatus, documentId, saveStatus == IDocumentService::OS_OK ? QString() : imtbase::GetWriteFailureMessage(*collectionPtr, QStringLiteral("Failed to insert new object"))});
}


template<class Base>
inline void TCollectionDocumentServiceWrap<Base>::DoCloseDocument(
			const QByteArray& taskId,
			const TaskParams& params)
{
	QMutexLocker locker(&this->m_mutex);

	OperationStatus status = this->CloseDocumentInternal(params.workspaceId, params.documentId);
	QString message;
	if (status != IDocumentService::OS_OK){
		switch (status){
			case IDocumentService::OS_INVALID_WORKSPACE_ID:
				message = QStringLiteral("Invalid workspace ID");
				break;
			case IDocumentService::OS_INVALID_DOCUMENT_ID:
				message = QStringLiteral("Invalid document ID");
				break;
			default:
				message = QStringLiteral("Close failed");
				break;
		}
	}
	this->CompleteTask(taskId, TaskResult{status, params.documentId, message});
}


typedef TCollectionDocumentServiceWrap<CDocumentServiceBase> CCollectionDocumentServiceBase;


} // namespace imtdoc
