// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtservergql/CCollectionDocumentServicePublisherComp.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/CollectionDocumentService.h>


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QList>
#include <QtCore/QMetaObject>
#include <QtCore/QPair>

// STL includes
#include <functional>

// ImtCore includes
#include <imtauth/IUserInfo.h>
#include <imtbase/imtbase.h>
#include <imtgql/CGqlRequestContextManager.h>
#include <imtgql/IGqlContext.h>
#include <imtgql/CGqlParamObject.h>
#include <imtdoc/CDocumentChangedEvent.h>
#include <imtdoc/CDocumentClosedEvent.h>
#include <imtdoc/CDocumentCreatedEvent.h>
#include <imtdoc/CDocumentDataLoadedEvent.h>
#include <imtdoc/CDocumentOpenedEvent.h>
#include <imtdoc/CDocumentRenamedEvent.h>
#include <imtdoc/CDocumentSavedAsEvent.h>
#include <imtdoc/CDocumentSavedEvent.h>
#include <imtdoc/CDocumentUndoRedoChangedEvent.h>
#include <imtdoc/imtdoc.h>
#include <imtservergql/imtservergql.h>


namespace imtservergql
{


// public methods

// reimplemented (icomp::CComponentBase)

void CCollectionDocumentServicePublisherComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	if (!IsAutoCloseEnabled()){
		return;
	}

	QObject::connect(
				&m_closeIdleDocumentsTimer,
				&QTimer::timeout,
				this,
				&CCollectionDocumentServicePublisherComp::CloseIdleDocuments);
	m_closeIdleDocumentsTimer.start(1000);
}


void CCollectionDocumentServicePublisherComp::OnComponentDestroyed()
{
	m_closeIdleDocumentsTimer.stop();
	m_closeIdleDocumentsTimer.disconnect();

	BaseClass::OnComponentDestroyed();
}


// reimplemented (imtgql::IGqlSubscriberController)

bool CCollectionDocumentServicePublisherComp::RegisterSubscription(
			const QByteArray& subscriptionId,
			const imtgql::CGqlRequest& gqlRequest,
			const imtrest::IRequest& networkRequest,
			QString& errorMessage)
{
	if (!BaseClass::RegisterSubscription(subscriptionId, gqlRequest, networkRequest, errorMessage)){
		return false;
	}

	const QByteArray workspaceId = GetSubscriberWorkspaceId(gqlRequest);
	MarkIndividualSubscription(workspaceId, GetSubscribedDocumentId(gqlRequest));

	if (gqlRequest.GetCommandId() == sdl::V1_0::imtbase::COnUndoRedoChangedGqlRequest::GetCommandId()){
		QMetaObject::invokeMethod(
			this,
			"SendCachedUndoRedoNotificationsToSubscriber",
			Qt::QueuedConnection,
			Q_ARG(QByteArray, subscriptionId),
			Q_ARG(QByteArray, workspaceId));
	}

	return true;
}


// protected methods

// reimplemented (imtgql::IGqlSubscriberController)

bool CCollectionDocumentServicePublisherComp::IsRequestSupported(const imtgql::CGqlRequest& gqlRequest) const
{
	if (!m_collectionIdAttrPtr.IsValid()){
		return BaseClass::IsRequestSupported(gqlRequest);
	}

	QByteArray collectionId = *m_collectionIdAttrPtr;
	QByteArray gqlCommandId = gqlRequest.GetCommandId();

	if (gqlCommandId == sdl::V1_0::imtbase::COnDocumentManagerChangedGqlRequest::GetCommandId() ||
		gqlCommandId == sdl::V1_0::imtbase::COnUndoRedoChangedGqlRequest::GetCommandId()){
		const imtgql::CGqlParamObject* inputParamPtr = gqlRequest.GetParamObject("input");
		if (inputParamPtr == nullptr){
			return false;
		}

		QByteArray requestCollectionId = inputParamPtr->GetParamArgumentValue("collectionId").toByteArray();

		return requestCollectionId == collectionId;
	}

	if (gqlCommandId == sdl::V1_0::imtbase::COnDocumentChangedGqlRequest::GetCommandId()){
		return !GetSubscribedDocumentId(gqlRequest).isEmpty();
	}

	return BaseClass::IsRequestSupported(gqlRequest);
}


// reimplemented (imtdoc::IDocumentServiceEventHandler)

bool CCollectionDocumentServicePublisherComp::ProcessEvent(imtdoc::CEventBase* eventPtr)
{
	eventPtr->Accept();

	bool retVal = false;

	retVal = retVal || OnDocumentCreated(eventPtr);
	retVal = retVal || OnDocumentOpened(eventPtr);
	retVal = retVal || OnDocumentRenamed(eventPtr);
	retVal = retVal || OnDocumentChanged(eventPtr);
	retVal = retVal || OnDocumentUndoRedoChanged(eventPtr);
	retVal = retVal || OnDocumentSaved(eventPtr);
	retVal = retVal || OnDocumentSavedAs(eventPtr);
	retVal = retVal || OnDocumentClosed(eventPtr);
	retVal = retVal || OnDocumentDataLoaded(eventPtr);

	return retVal;
}


bool CCollectionDocumentServicePublisherComp::OnDocumentCreated(imtdoc::CEventBase* eventPtr) const
{
	imtdoc::CDocumentCreatedEvent* concreteEventPtr = dynamic_cast<imtdoc::CDocumentCreatedEvent*>(eventPtr);
	if (concreteEventPtr == nullptr){
		return false;
	}

	imtdoc::IDocumentService::DocumentNotification notification;
	FillDocumentNotification(concreteEventPtr, notification);
	FillNameProviderFlag(notification);

	sdl::V1_0::imtbase::CDocumentServiceNotification sdlNotification;
	FillSdlNotification(concreteEventPtr, notification, sdl::V1_0::imtbase::EDocumentOperation::NewDocumentCreated, sdlNotification);

	PublishRepresentation(sdl::V1_0::imtbase::COnDocumentManagerChangedGqlRequest::GetCommandId(), notification.workspaceId, sdlNotification);

	TrackDocument(notification.workspaceId, notification.documentId);

	return true;
}


bool CCollectionDocumentServicePublisherComp::OnDocumentOpened(imtdoc::CEventBase* eventPtr) const
{
	imtdoc::CDocumentOpenedEvent* concreteEventPtr = dynamic_cast<imtdoc::CDocumentOpenedEvent*>(eventPtr);
	if (concreteEventPtr == nullptr){
		return false;
	}

	imtdoc::IDocumentService::DocumentNotification notification;
	FillDocumentNotification(concreteEventPtr, notification);
	FillNameProviderFlag(notification);

	sdl::V1_0::imtbase::CDocumentServiceNotification sdlNotification;
	FillSdlNotification(concreteEventPtr, notification, sdl::V1_0::imtbase::EDocumentOperation::DocumentOpened, sdlNotification);

	PublishRepresentation(sdl::V1_0::imtbase::COnDocumentManagerChangedGqlRequest::GetCommandId(), notification.workspaceId, sdlNotification);

	TrackDocument(notification.workspaceId, notification.documentId);

	return true;
}


bool CCollectionDocumentServicePublisherComp::OnDocumentRenamed(imtdoc::CEventBase* eventPtr) const
{
	imtdoc::CDocumentRenamedEvent* concreteEventPtr = dynamic_cast<imtdoc::CDocumentRenamedEvent*>(eventPtr);
	if (concreteEventPtr == nullptr){
		return false;
	}

	imtdoc::IDocumentService::DocumentNotification notification;
	FillDocumentNotification(concreteEventPtr, notification);

	sdl::V1_0::imtbase::CDocumentServiceNotification sdlNotification;
	FillSdlNotification(concreteEventPtr, notification, sdl::V1_0::imtbase::EDocumentOperation::DocumentRenamed, sdlNotification);

	PublishRepresentation(sdl::V1_0::imtbase::COnDocumentManagerChangedGqlRequest::GetCommandId(), notification.workspaceId, sdlNotification);

	return true;
}


bool CCollectionDocumentServicePublisherComp::OnDocumentChanged(imtdoc::CEventBase* eventPtr) const
{
	imtdoc::CDocumentChangedEvent* concreteEventPtr = dynamic_cast<imtdoc::CDocumentChangedEvent*>(eventPtr);
	if (concreteEventPtr == nullptr){
		return false;
	}

	imtdoc::IDocumentService::DocumentNotification notification;
	FillDocumentNotification(concreteEventPtr, notification);

	sdl::V1_0::imtbase::CDocumentServiceNotification sdlNotification;
	FillSdlNotification(concreteEventPtr, notification, sdl::V1_0::imtbase::EDocumentOperation::DocumentChanged, sdlNotification);
	const imtdoc::IDocumentChangeNotificationConverter* converterPtr = GetDocumentChangeNotificationConverter(notification.typeId);
	if (converterPtr != nullptr){
		const QByteArrayList changeIds = converterPtr->GetChangeNotificationIds(
					concreteEventPtr->GetChangeSet(),
					concreteEventPtr->GetDocument());
		sdlNotification.changeIds.Emplace();
		sdlNotification.changeIds->FromList(changeIds);
	}

	// The change is published on the thread of the request that made it: the client of the request knows its ID
	const imtgql::IGqlContext* requestContextPtr = imtgql::CGqlRequestContextManager::GetContext();
	if (requestContextPtr != nullptr){
		const QByteArray requestId = requestContextPtr->GetHeaders().value(imtbase::s_requestIdHeaderId.toLower());
		if (imtbase::isValidUuid(requestId)){
			sdlNotification.requestId = requestId;
		}
	}

	PublishRepresentation(sdl::V1_0::imtbase::COnDocumentManagerChangedGqlRequest::GetCommandId(), notification.workspaceId, sdlNotification);
	PublishRepresentation(sdl::V1_0::imtbase::COnDocumentChangedGqlRequest::GetCommandId(), notification.workspaceId, sdlNotification, notification.documentId);

	return true;
}


bool CCollectionDocumentServicePublisherComp::OnDocumentUndoRedoChanged(imtdoc::CEventBase* eventPtr) const
{
	imtdoc::CDocumentUndoRedoChangedEvent* concreteEventPtr = dynamic_cast<imtdoc::CDocumentUndoRedoChangedEvent*>(eventPtr);
	if (concreteEventPtr == nullptr){
		return false;
	}

	const idoc::IUndoManager& undoManager = concreteEventPtr->GetUndoManager();
	CachedUndoRedoState cachedState;
	cachedState.isDirty = concreteEventPtr->IsDocumentDirty();
	cachedState.availableUndoSteps = undoManager.GetAvailableUndoSteps();
	cachedState.availableRedoSteps = undoManager.GetAvailableRedoSteps();
	cachedState.undoLevelDescriptions.reserve(cachedState.availableUndoSteps);
	cachedState.redoLevelDescriptions.reserve(cachedState.availableRedoSteps);
	for (int i = 0; i < cachedState.availableUndoSteps; i++){
		cachedState.undoLevelDescriptions.append(undoManager.GetUndoLevelDescription(i));
	}
	for (int i = 0; i < cachedState.availableRedoSteps; i++){
		cachedState.redoLevelDescriptions.append(undoManager.GetRedoLevelDescription(i));
	}

	const QByteArray documentId = concreteEventPtr->GetDocumentId();
	{
		QMutexLocker locker(&m_trackedDocumentsMutex);
		TrackedDocument& trackedDocument = m_trackedDocuments[documentId];
		trackedDocument.workspaceId = concreteEventPtr->GetWorkspaceId();
		trackedDocument.hasUndoRedoState = true;
		trackedDocument.undoRedoState = cachedState;
	}

	sdl::V1_0::imtbase::CUndoInfo sdlNotification;
	FillUndoInfoFromCache(
		documentId,
		cachedState.isDirty,
		cachedState.availableUndoSteps,
		cachedState.availableRedoSteps,
		cachedState.undoLevelDescriptions,
		cachedState.redoLevelDescriptions,
		sdlNotification);

	PublishRepresentation(
		sdl::V1_0::imtbase::COnUndoRedoChangedGqlRequest::GetCommandId(),
		concreteEventPtr->GetWorkspaceId(),
		sdlNotification);

	return true;
}


bool CCollectionDocumentServicePublisherComp::OnDocumentSaved(imtdoc::CEventBase* eventPtr) const
{
	imtdoc::CDocumentSavedEvent* concreteEventPtr = dynamic_cast<imtdoc::CDocumentSavedEvent*>(eventPtr);
	if (concreteEventPtr == nullptr){
		return false;
	}

	imtdoc::IDocumentService::DocumentNotification notification;
	FillDocumentNotification(concreteEventPtr, notification);

	sdl::V1_0::imtbase::CDocumentServiceNotification sdlNotification;
	FillSdlNotification(concreteEventPtr, notification, sdl::V1_0::imtbase::EDocumentOperation::DocumentSaved, sdlNotification);

	PublishRepresentation(sdl::V1_0::imtbase::COnDocumentManagerChangedGqlRequest::GetCommandId(), notification.workspaceId, sdlNotification);

	return true;
}


bool CCollectionDocumentServicePublisherComp::OnDocumentSavedAs(imtdoc::CEventBase* eventPtr) const
{
	imtdoc::CDocumentSavedAsEvent* concreteEventPtr = dynamic_cast<imtdoc::CDocumentSavedAsEvent*>(eventPtr);
	if (concreteEventPtr == nullptr){
		return false;
	}

	imtdoc::IDocumentService::DocumentNotification notification;
	FillDocumentNotification(concreteEventPtr, notification);

	sdl::V1_0::imtbase::CDocumentServiceNotification sdlNotification;
	FillSdlNotification(concreteEventPtr, notification, sdl::V1_0::imtbase::EDocumentOperation::DocumentSavedAs, sdlNotification);

	PublishRepresentation(sdl::V1_0::imtbase::COnDocumentManagerChangedGqlRequest::GetCommandId(), notification.workspaceId, sdlNotification);

	return true;
}


bool CCollectionDocumentServicePublisherComp::OnDocumentClosed(imtdoc::CEventBase* eventPtr) const
{
	imtdoc::CDocumentClosedEvent* concreteEventPtr = dynamic_cast<imtdoc::CDocumentClosedEvent*>(eventPtr);
	if (concreteEventPtr == nullptr){
		return false;
	}

	sdl::V1_0::imtbase::CDocumentServiceNotification sdlNotification;
	sdlNotification.documentOperation = sdl::V1_0::imtbase::EDocumentOperation::DocumentClosed;
	sdlNotification.documentId = concreteEventPtr->GetDocumentId();
	sdlNotification.documentName.emplace();

	PublishRepresentation(sdl::V1_0::imtbase::COnDocumentManagerChangedGqlRequest::GetCommandId(), concreteEventPtr->GetWorkspaceId(), sdlNotification);

	UntrackDocument(concreteEventPtr->GetDocumentId());

	return true;
}


bool CCollectionDocumentServicePublisherComp::OnDocumentDataLoaded(imtdoc::CEventBase* eventPtr) const
{
	imtdoc::CDocumentDataLoadedEvent* concreteEventPtr = dynamic_cast<imtdoc::CDocumentDataLoadedEvent*>(eventPtr);
	if (concreteEventPtr == nullptr){
		return false;
	}

	imtdoc::IDocumentService::DocumentNotification notification;
	FillDocumentNotification(concreteEventPtr, notification);

	sdl::V1_0::imtbase::CDocumentServiceNotification sdlNotification;
	FillSdlNotification(concreteEventPtr, notification, sdl::V1_0::imtbase::EDocumentOperation::DocumentDataLoaded, sdlNotification);

	PublishRepresentation(sdl::V1_0::imtbase::COnDocumentManagerChangedGqlRequest::GetCommandId(), notification.workspaceId, sdlNotification);

	return true;
}


void CCollectionDocumentServicePublisherComp::FillDocumentNotification(
			const imtdoc::CEventBase* eventPtr,
			imtdoc::IDocumentService::DocumentNotification& notification) const
{
	notification.workspaceId = eventPtr->GetWorkspaceId();
	notification.documentId = eventPtr->GetDocumentId();
	notification.typeId = eventPtr->GetDocumentTypeId();
	notification.name = eventPtr->GetDocumentName();
	notification.isDirty = eventPtr->IsDocumentDirty();
}


void CCollectionDocumentServicePublisherComp::FillSdlNotification(
			const imtdoc::CEventBase* eventPtr,
			const imtdoc::IDocumentService::DocumentNotification& notification,
			sdl::V1_0::imtbase::EDocumentOperation operation,
			sdl::V1_0::imtbase::CDocumentServiceNotification& sdlNotification) const
{
	sdlNotification.documentOperation = operation;
	sdlNotification.documentId = notification.documentId;
	sdlNotification.documentName = notification.name;
	sdlNotification.objectId = imtdoc::SourceRefToObjectId(eventPtr->GetDocumentSourceRef());
	sdlNotification.objectTypeId = notification.typeId;
	sdlNotification.isDirty = notification.isDirty;
	sdlNotification.hasNameProvider = notification.hasNameProvider;
}


void CCollectionDocumentServicePublisherComp::FillNameProviderFlag(
			imtdoc::IDocumentService::DocumentNotification& notification) const
{
	if (!m_documentServiceCompPtr.IsValid()){
		return;
	}

	const imtdoc::IDocumentService::DocumentList documentList =
				m_documentServiceCompPtr->GetOpenedDocumentList(notification.workspaceId);
	for (const imtdoc::IDocumentService::DocumentListItem& documentInfo: documentList){
		if (documentInfo.documentId == notification.documentId){
			notification.hasNameProvider = documentInfo.hasNameProvider;

			return;
		}
	}
}


bool CCollectionDocumentServicePublisherComp::IsAutoCloseEnabled() const
{
	return m_closeDocumentTimeoutAttrPtr.IsValid() && (*m_closeDocumentTimeoutAttrPtr > 0);
}


void CCollectionDocumentServicePublisherComp::TrackDocument(
			const QByteArray& workspaceId,
			const QByteArray& documentId) const
{
	if (documentId.isEmpty() || !IsAutoCloseEnabled()){
		return;
	}

	QMutexLocker locker(&m_trackedDocumentsMutex);

	TrackedDocument& trackedDocument = m_trackedDocuments[documentId];
	trackedDocument.workspaceId = workspaceId;
	trackedDocument.lastSubscriberSeenSecs = QDateTime::currentSecsSinceEpoch();
}


void CCollectionDocumentServicePublisherComp::UntrackDocument(const QByteArray& documentId) const
{
	QMutexLocker locker(&m_trackedDocumentsMutex);

	m_trackedDocuments.remove(documentId);
}


void CCollectionDocumentServicePublisherComp::MarkIndividualSubscription(
			const QByteArray& workspaceId,
			const QByteArray& documentId) const
{
	if (documentId.isEmpty() || workspaceId.isEmpty()){
		return;
	}

	QMutexLocker locker(&m_trackedDocumentsMutex);

	auto foundIter = m_trackedDocuments.find(documentId);
	if (foundIter == m_trackedDocuments.end()){
		return;
	}

	if (foundIter.value().workspaceId != workspaceId){
		return;
	}

	foundIter.value().hasIndividualSubscription = true;
	foundIter.value().lastSubscriberSeenSecs = QDateTime::currentSecsSinceEpoch();
}


bool CCollectionDocumentServicePublisherComp::HasActiveSingleDocumentChangedSubscriber(
			const QByteArray& workspaceId,
			const QByteArray& documentId) const
{
	QMutexLocker locker(&m_mutex);

	return HasActiveSingleDocumentChangedSubscriberNoLock(workspaceId, documentId);
}


bool CCollectionDocumentServicePublisherComp::HasActiveSingleDocumentChangedSubscriberNoLock(
			const QByteArray& workspaceId,
			const QByteArray& documentId) const
{
	for (const RequestNetworks& entry : m_registeredSubscribers){
		if (entry.networkRequests.isEmpty()){
			continue;
		}

		if (GetSubscribedDocumentId(entry.gqlRequest) != documentId){
			continue;
		}

		if (GetSubscriberWorkspaceId(entry.gqlRequest) == workspaceId){
			return true;
		}
	}

	return false;
}


QByteArray CCollectionDocumentServicePublisherComp::GetSubscribedDocumentId(const imtgql::CGqlRequest& gqlRequest) const
{
	if (!m_collectionIdAttrPtr.IsValid()){
		return QByteArray();
	}

	if (gqlRequest.GetCommandId() != sdl::V1_0::imtbase::COnDocumentChangedGqlRequest::GetCommandId()){
		return QByteArray();
	}

	const imtgql::CGqlParamObject* inputParamPtr = gqlRequest.GetParamObject("input");
	if (inputParamPtr == nullptr){
		return QByteArray();
	}

	if (inputParamPtr->GetParamArgumentValue("collectionId").toByteArray() != *m_collectionIdAttrPtr){
		return QByteArray();
	}

	return inputParamPtr->GetParamArgumentValue("id").toByteArray();
}


QByteArray CCollectionDocumentServicePublisherComp::GetSubscriberWorkspaceId(const imtgql::CGqlRequest& gqlRequest) const
{
	return GetDocumentWorkspaceId(gqlRequest);
}


void CCollectionDocumentServicePublisherComp::FillUndoInfoFromCache(
			const QByteArray& documentId,
			bool isDirty,
			int availableUndoSteps,
			int availableRedoSteps,
			const QList<QString>& undoLevelDescriptions,
			const QList<QString>& redoLevelDescriptions,
			sdl::V1_0::imtbase::CUndoInfo& sdlNotification) const
{
	sdlNotification.documentId = documentId;
	sdlNotification.status.emplace().status = sdl::V1_0::imtbase::EUndoStatus::Success;
	sdlNotification.isDirty = isDirty;
	sdlNotification.availableUndoSteps = availableUndoSteps;
	sdlNotification.availableRedoSteps = availableRedoSteps;
	sdlNotification.undoLevelDescriptions.emplace();
	sdlNotification.redoLevelDescriptions.emplace();
	for (const QString& levelDescription : undoLevelDescriptions){
		sdlNotification.undoLevelDescriptions->append(levelDescription);
	}
	for (const QString& levelDescription : redoLevelDescriptions){
		sdlNotification.redoLevelDescriptions->append(levelDescription);
	}
}


const imtdoc::IDocumentChangeNotificationConverter* CCollectionDocumentServicePublisherComp::GetDocumentChangeNotificationConverter(const QByteArray& typeId) const
{
	int typeIdCount = m_documentTypeIdsAttrPtr.GetCount();
	int converterCount = m_convertersCompPtr.GetCount();
	int count = qMin(typeIdCount, converterCount);
	for (int i = 0; i < count; i++){
		if (m_documentTypeIdsAttrPtr[i] == typeId){
			return m_convertersCompPtr[i];
		}
	}

	return nullptr;
}


void CCollectionDocumentServicePublisherComp::SendCachedUndoRedoNotificationsToSubscriber(
			const QByteArray& subscriptionId,
			const QByteArray& workspaceId)
{
	if (subscriptionId.isEmpty() || workspaceId.isEmpty()){
		return;
	}

	QMutexLocker subscribersLocker(&m_mutex);
	QList<sdl::V1_0::imtbase::CUndoInfo> notifications;
	{
		QMutexLocker trackedDocumentsLocker(&m_trackedDocumentsMutex);
		for (auto it = m_trackedDocuments.constBegin(); it != m_trackedDocuments.constEnd(); ++it){
			const TrackedDocument& trackedDocument = it.value();
			if (trackedDocument.workspaceId != workspaceId || !trackedDocument.hasUndoRedoState){
				continue;
			}

			sdl::V1_0::imtbase::CUndoInfo notification;
			FillUndoInfoFromCache(
				it.key(),
				trackedDocument.undoRedoState.isDirty,
				trackedDocument.undoRedoState.availableUndoSteps,
				trackedDocument.undoRedoState.availableRedoSteps,
				trackedDocument.undoRedoState.undoLevelDescriptions,
				trackedDocument.undoRedoState.redoLevelDescriptions,
				notification);
			notifications.append(notification);
		}
	}

	QList<const imtrest::IRequest*> networkRequests;
	for (const RequestNetworks& entry : m_registeredSubscribers){
		auto foundIter = entry.networkRequests.constFind(subscriptionId);
		if (foundIter == entry.networkRequests.constEnd()){
			continue;
		}

		networkRequests.append(foundIter.value());
	}

	if (networkRequests.isEmpty()){
		return;
	}

	for (const sdl::V1_0::imtbase::CUndoInfo& notification : notifications){
		QJsonObject jsonObject;
		if (!notification.WriteToJsonObject(jsonObject)){
			Q_ASSERT(false);
			continue;
		}

		QJsonDocument jsonDoc;
		jsonDoc.setObject(jsonObject);
		const QByteArray data = jsonDoc.toJson(QJsonDocument::Compact);

		for (const imtrest::IRequest* networkRequestPtr : networkRequests){
			Q_ASSERT(networkRequestPtr != nullptr);
			if (networkRequestPtr == nullptr){
				continue;
			}

			PushDataToSubscriber(
				subscriptionId,
				sdl::V1_0::imtbase::COnUndoRedoChangedGqlRequest::GetCommandId(),
				data,
				*networkRequestPtr);
		}
	}
}


void CCollectionDocumentServicePublisherComp::CloseIdleDocuments()
{
	if (!m_documentServiceCompPtr.IsValid() || !IsAutoCloseEnabled()){
		return;
	}

	const qint64 timeout = *m_closeDocumentTimeoutAttrPtr;
	const qint64 now = QDateTime::currentSecsSinceEpoch();

	QList<QPair<QByteArray, QByteArray> > documentsToClose; // workspaceId, documentId

	{
		QMutexLocker subscribersLocker(&m_mutex);
		QMutexLocker trackedDocumentsLocker(&m_trackedDocumentsMutex);

		for (auto it = m_trackedDocuments.begin(); it != m_trackedDocuments.end(); ){
			if (!it.value().hasIndividualSubscription){
				++it;

				continue;
			}

			if (HasActiveSingleDocumentChangedSubscriberNoLock(it.value().workspaceId, it.key())){
				it.value().lastSubscriberSeenSecs = now;
				++it;

				continue;
			}

			if ((now - it.value().lastSubscriberSeenSecs) < timeout){
				++it;

				continue;
			}

			documentsToClose.append(qMakePair(it.value().workspaceId, it.key()));
			it = m_trackedDocuments.erase(it);
		}
	}

	if (documentsToClose.isEmpty()){
		return;
	}

	for (const QPair<QByteArray, QByteArray>& document : documentsToClose){
		imtdoc::IDocumentService::TaskParams taskParams;
		taskParams.workspaceId = document.first;
		taskParams.documentId = document.second;

		QByteArray taskId = m_documentServiceCompPtr->BeginDocumentTask(imtdoc::IDocumentService::TT_CLOSE, taskParams);
		m_documentServiceCompPtr->WaitForTaskFinished(taskId);
	}
}


} // namespace imtservergql
