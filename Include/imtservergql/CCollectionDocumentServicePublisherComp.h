// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QJsonDocument>
#include <QtCore/QMap>
#include <QtCore/QMutex>
#include <QtCore/QPair>
#include <QtCore/QTimer>

// ImtCore includes
#include <imtdoc/IDocumentChangeNotificationConverter.h>
#include <imtdoc/IDocumentService.h>
#include <imtdoc/IDocumentServiceEventHandler.h>
#include <imtservergql/CGqlPublisherCompBase.h>

// ImtCore includes
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/CollectionDocumentService_fwd.h>


namespace imtservergql
{


class CCollectionDocumentServicePublisherComp:
	public QObject,
	public CGqlPublisherCompBase,
	virtual public imtdoc::IDocumentServiceEventHandler
{
	Q_OBJECT
public:
	typedef CGqlPublisherCompBase BaseClass;

	I_BEGIN_COMPONENT(CCollectionDocumentServicePublisherComp)
		I_REGISTER_INTERFACE(imtdoc::IDocumentServiceEventHandler)
		I_ASSIGN(m_collectionIdAttrPtr, "CollectionId", "Collection ID", true, "DummyCollection");
		I_ASSIGN(m_documentServiceCompPtr, "DocumentService", "Document service used to close documents without active subscribers", false, "DocumentService");
		I_ASSIGN_MULTI_0(m_documentTypeIdsAttrPtr, "DocumentTypeIds", "List of document type-IDs related to converters ('DocumentChangeNotificationConverters')", false);
		I_ASSIGN_MULTI_0(m_convertersCompPtr, "DocumentChangeNotificationConverters", "List of converters of document change sets to notification change IDs related to document types ('DocumentChangeNotificationConverterObjectTypeIdList')", false);
		I_ASSIGN(m_closeDocumentTimeoutAttrPtr, "CloseDocumentTimeout", "Time (in seconds) a document may stay open after its last individual OnDocumentChanged subscriber is gone before it is closed. Values less or equal to zero disable automatic closing", true, 30);
	I_END_COMPONENT;

	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

	// reimplemented (imtgql::IGqlSubscriberController)
	virtual bool RegisterSubscription(
				const QByteArray& subscriptionId,
				const imtgql::CGqlRequest& gqlRequest,
				const imtrest::IRequest& networkRequest,
				QString& errorMessage) override;

protected:
	// reimplemented (imtgql::IGqlSubscriberController)
	virtual bool IsRequestSupported(const imtgql::CGqlRequest& gqlRequest) const override;

	// reimplemented (imtdoc::IDocumentServiceEventHandler)
	virtual bool ProcessEvent(imtdoc::CEventBase* eventPtr) override;

protected:
	virtual bool OnDocumentCreated(imtdoc::CEventBase* eventPtr) const;
	virtual bool OnDocumentOpened(imtdoc::CEventBase* eventPtr) const;
	virtual bool OnDocumentRenamed(imtdoc::CEventBase* eventPtr) const;
	virtual bool OnDocumentChanged(imtdoc::CEventBase* eventPtr) const;
	virtual bool OnDocumentUndoRedoChanged(imtdoc::CEventBase* eventPtr) const;
	virtual bool OnDocumentSaved(imtdoc::CEventBase* eventPtr) const;
	virtual bool OnDocumentSavedAs(imtdoc::CEventBase* eventPtr) const;
	virtual bool OnDocumentClosed(imtdoc::CEventBase* eventPtr) const;
	virtual bool OnDocumentDataLoaded(imtdoc::CEventBase* eventPtr) const;

protected:
	void FillDocumentNotification(
				const imtdoc::CEventBase* eventPtr,
				imtdoc::IDocumentService::DocumentNotification& notification) const;
	void FillSdlNotification(
				const imtdoc::CEventBase* eventPtr,
				const imtdoc::IDocumentService::DocumentNotification& notification,
				sdl::V1_0::imtbase::EDocumentOperation operation,
				sdl::V1_0::imtbase::CDocumentServiceNotification& sdlNotification) const;
	/**
		Resolve \c hasNameProvider for the document referenced by \a notification
		using the attached document service.

		\note Must only be called from event handlers which are invoked outside of
		the document service's internal locks (document created / document opened).
	*/
	void FillNameProviderFlag(imtdoc::IDocumentService::DocumentNotification& notification) const;

	/**
		Return \c true when the automatic closing of idle documents is enabled,
		i.e.\ when a positive CloseDocumentTimeout is configured.
	*/
	bool IsAutoCloseEnabled() const;
	/**
		Start tracking an open document instance.

		\note The close timeout is not started here. It only becomes active after
		at least one individual OnDocumentChanged subscription for this document
		has been registered (see \c MarkIndividualSubscription).
	*/
	void TrackDocument(const QByteArray& workspaceId, const QByteArray& documentId) const;
	/**
		Stop tracking a document instance (e.g.\ once it has been closed).
	*/
	void UntrackDocument(const QByteArray& workspaceId, const QByteArray& documentId) const;
	/**
		Remember that an individual OnDocumentChanged subscription was made for
		\a documentId by \a workspaceId. Starting from this moment the document is
		subject to the close timeout.
	*/
	void MarkIndividualSubscription(const QByteArray& workspaceId, const QByteArray& documentId) const;
	/**
		Return \c true when at least one registered subscriber listens to the
		OnDocumentChanged command of this collection for the given
		(\a workspaceId, \a documentId) pair.
	*/
	bool HasActiveSingleDocumentChangedSubscriber(const QByteArray& workspaceId, const QByteArray& documentId) const;
	bool HasActiveSingleDocumentChangedSubscriberNoLock(const QByteArray& workspaceId, const QByteArray& documentId) const;
	/**
		Extract the document ID of an individual OnDocumentChanged subscription
		of this collection. Returns an empty value for any other request.
	*/
	QByteArray GetSubscribedDocumentId(const imtgql::CGqlRequest& gqlRequest) const;
	QByteArray GetSubscriberWorkspaceId(const imtgql::CGqlRequest& gqlRequest) const;
	void FillUndoInfoFromCache(
				const QByteArray& documentId,
				bool isDirty,
				int availableUndoSteps,
				int availableRedoSteps,
				const QList<QString>& undoLevelDescriptions,
				const QList<QString>& redoLevelDescriptions,
				sdl::V1_0::imtbase::CUndoInfo& sdlNotification) const;
	const imtdoc::IDocumentChangeNotificationConverter* GetDocumentChangeNotificationConverter(const QByteArray& typeId) const;

	template<class Representation>
	void PublishRepresentation(
		const QByteArray& commandId,
		const QByteArray& workspaceId,
		const Representation& representation,
		const QByteArray& documentId = QByteArray()) const;

protected Q_SLOTS:
	/**
		Close every tracked document which had an individual OnDocumentChanged
		subscription and whose grace period without an active subscriber has elapsed.
	*/
	void CloseIdleDocuments();
	void SendCachedUndoRedoNotificationsToSubscriber(
				const QByteArray& subscriptionId,
				const QByteArray& workspaceId);

private:
	I_ATTR(QByteArray, m_collectionIdAttrPtr);
	I_REF(imtdoc::IDocumentService, m_documentServiceCompPtr);
	I_MULTIATTR(QByteArray, m_documentTypeIdsAttrPtr);
	I_MULTIREF(imtdoc::IDocumentChangeNotificationConverter, m_convertersCompPtr);
	I_ATTR(int, m_closeDocumentTimeoutAttrPtr);

private:
	struct CachedUndoRedoState
	{
		bool isDirty = false;
		int availableUndoSteps = 0;
		int availableRedoSteps = 0;
		QList<QString> undoLevelDescriptions;
		QList<QString> redoLevelDescriptions;
	};

	struct TrackedDocument
	{
		bool hasIndividualSubscription = false; ///< \c true after the first individual OnDocumentChanged subscription for this document.
		qint64 lastSubscriberSeenSecs = 0; ///< Timestamp (in seconds since epoch) of the last moment an active subscriber was observed.
		bool hasUndoRedoState = false;
		CachedUndoRedoState undoRedoState;
	};

	mutable QMutex m_trackedDocumentsMutex;
	mutable QMap<QPair<QByteArray, QByteArray>, TrackedDocument> m_trackedDocuments; // (workspaceId, documentId) -> tracking info
	QTimer m_closeIdleDocumentsTimer; ///< Periodically closes tracked documents without active subscribers.
};


// privte methods

template<class Representation>
void CCollectionDocumentServicePublisherComp::PublishRepresentation(
			const QByteArray& commandId,
			const QByteArray& workspaceId,
			const Representation& representation,
			const QByteArray& documentId) const
{
	QJsonObject jsonObject;
	if (!representation.WriteToJsonObject(jsonObject)){
		Q_ASSERT(false);
	}

	QJsonDocument jsonDoc;
	jsonDoc.setObject(jsonObject);

	QByteArray data = jsonDoc.toJson(QJsonDocument::Compact);

	QMutexLocker locker(&m_mutex);
	for (const RequestNetworks& networkRequest : m_registeredSubscribers){
		if (!workspaceId.isEmpty()){
			const QByteArray subscriberWorkspaceId = GetSubscriberWorkspaceId(networkRequest.gqlRequest);
			if (!subscriberWorkspaceId.isEmpty() && subscriberWorkspaceId != workspaceId){
				continue;
			}
		}

		if (!documentId.isEmpty()){
			const QByteArray subscribedDocumentId = GetSubscribedDocumentId(networkRequest.gqlRequest);
			if (!subscribedDocumentId.isEmpty() && subscribedDocumentId != documentId){
				continue;
			}
		}

		if (commandId == networkRequest.gqlRequest.GetCommandId()){
			for (auto it = networkRequest.networkRequests.constBegin(); it != networkRequest.networkRequests.constEnd(); ++it) {
				for (const imtrest::IRequest* requestPtr : it.value()) {
					Q_ASSERT(requestPtr != nullptr);
					if (requestPtr != nullptr) {
						PushDataToSubscriber(it.key(), commandId, data, *requestPtr);
					}
				}
			}
		}
	}
}


} // namespace imtservergql
