// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtservergql/CObjectCollectionChangeNotifierComp.h>


// Qt includes
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

// ImtCore includes
#include <imtbase/IOperationContext.h>
#include <imtauth/IDocumentShareManager.h>
#include <imtauth/IDocumentTenantTransfer.h>
#include <imtauthgql/imtauthgql.h>
#include <imtgql/CGqlRequestContextManager.h>
#include <imtgql/imtgql.h>
#include <imtservergql/DocumentSharing.h>


namespace imtservergql
{


// protected methods

// reimplemented (imtgql::IGqlSubscriberController)

bool CObjectCollectionChangeNotifierComp::IsRequestSupported(const imtgql::CGqlRequest& gqlRequest) const
{
	bool isSupported = false;
	if (m_collectionIdAttrPtr.IsValid()){
		QByteArray collectionId = *m_collectionIdAttrPtr;
		QByteArray gqlCommandId = gqlRequest.GetCommandId();
		
		isSupported = gqlCommandId == QByteArrayLiteral("On") + collectionId + QByteArrayLiteral("CollectionChanged");
	}

	if (isSupported){
		return true;
	}

	return BaseClass::IsRequestSupported(gqlRequest);
}


bool CObjectCollectionChangeNotifierComp::IsOpenFor(SubscriberKind subscriberKind, const imtgql::CGqlRequest& /*gqlRequest*/) const
{
	switch (subscriberKind){
	case SK_USER:
		return *m_isOpenToUsersAttrPtr || m_readPermissionsAttrPtr.GetCount() > 0;
	default:
		return false;
	}
}


// reimplemented (icomp::CComponentBase)

void CObjectCollectionChangeNotifierComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	if (m_objectCollectionModelCompPtr.IsValid()){
		m_objectCollectionModelCompPtr->AttachObserver(this);
	}

	if (m_documentShareManagerModelCompPtr.IsValid()){
		m_documentShareManagerModelCompPtr->AttachObserver(&m_sharesObserver);
	}
}


void CObjectCollectionChangeNotifierComp::OnComponentDestroyed()
{
	m_sharesObserver.EnsureModelDetached();

	if (m_objectCollectionModelCompPtr.IsValid()){
		m_objectCollectionModelCompPtr->DetachObserver(this);
	}

	BaseClass::OnComponentDestroyed();
}


// reimplemented (imod::CSingleModelObserverBase)

void CObjectCollectionChangeNotifierComp::OnUpdate(const istd::IChangeable::ChangeSet& changeSet)
{
	if (!m_requestManagerCompPtr.IsValid()){
		return;
	}

	QByteArray collectionChangedCommandId;
	if (m_collectionIdAttrPtr.IsValid() && !(*m_collectionIdAttrPtr).isEmpty()){
		collectionChangedCommandId = QByteArrayLiteral("On") + *m_collectionIdAttrPtr + QByteArrayLiteral("CollectionChanged");
	}

	if (collectionChangedCommandId.isEmpty() && m_commandIdsAttrPtr.GetCount() <= 0){
		return;
	}

	QByteArray itemId;
	QByteArrayList changedIds;
	QJsonObject dataObject;
	bool isRemoved = false;
	bool isAllChanged = false;
	bool recognized = false;

	if (changeSet.Contains(imtbase::ICollectionInfo::CF_ADDED)){
		itemId = changeSet.GetChangeInfo(imtbase::ICollectionInfo::CN_ELEMENT_INSERTED).toByteArray();
		dataObject.insert("typeOperation", "inserted");
		recognized = true;
	}
	else if (changeSet.Contains(imtbase::ICollectionInfo::CF_REMOVED)){
		QVariant changeInfo = changeSet.GetChangeInfo(imtbase::ICollectionInfo::CN_ELEMENTS_REMOVED);
		if (changeInfo.isValid()){
			imtbase::ICollectionInfo::MultiElementNotifierInfo info = changeInfo.value<imtbase::ICollectionInfo::MultiElementNotifierInfo>();

			changedIds = info.elementIds;
			QJsonArray removedItemsArray;
			for (const QByteArray& elementId: info.elementIds){
				removedItemsArray.append(QJsonValue(QString(elementId)));
			}

			dataObject.insert("itemIds", removedItemsArray);
		}
		dataObject.insert("typeOperation", "removed");
		isRemoved = true;
		recognized = true;
	}
	else if (changeSet.Contains(imtbase::ICollectionInfo::CF_ELEMENT_DESCRIPTION_CHANGED)){
		itemId = changeSet.GetChangeInfo(imtbase::ICollectionInfo::CN_ELEMENT_DESCRIPTION_CHANGED).toByteArray();
		dataObject.insert("typeOperation", "updated");
		recognized = true;
	}
	else if (changeSet.Contains(imtbase::ICollectionInfo::CF_ELEMENT_RENAMED)){
		itemId = changeSet.GetChangeInfo(imtbase::ICollectionInfo::CN_ELEMENT_RENAMED).toByteArray();
		dataObject.insert("typeOperation", "updated");
		recognized = true;
	}
	else if (changeSet.Contains(imtbase::ICollectionInfo::CF_ELEMENT_STATE)){
		itemId = changeSet.GetChangeInfo(imtbase::ICollectionInfo::CN_ELEMENT_STATE).toByteArray();
		dataObject.insert("typeOperation", "updated");
		recognized = true;
	}
	else if (changeSet.Contains(imtbase::IObjectCollection::CF_OBJECT_DATA_CHANGED)){
		itemId = changeSet.GetChangeInfo(imtbase::IObjectCollection::CN_OBJECT_DATA_CHANGED).toByteArray();
		dataObject.insert("typeOperation", "updated");
		recognized = true;
	}
	else if (changeSet.GetChangeInfo(imtbase::ICollectionInfo::CN_ALL_CHANGED).isValid()){
		// A move may name the changed bindings for routing, but a refresh itself has no object IDs.
		changedIds = changeSet.GetChangeInfo(imtbase::ICollectionInfo::CN_ALL_CHANGED)
						.value<imtbase::ICollectionInfo::MultiElementNotifierInfo>().elementIds;
		dataObject.insert("typeOperation", "updated");
		isAllChanged = true;
		recognized = true;
	}

	if (!recognized){
		return;
	}

	QVariant operationContext = changeSet.GetChangeInfo(imtbase::IOperationContext::OPERATION_CONTEXT_INFO);
	if (operationContext.isValid()){
		QJsonObject operationContextObject;

		imtbase::IOperationContext::OperationContextInfo info = operationContext.value<imtbase::IOperationContext::OperationContextInfo>();
		operationContextObject.insert("ownerId", QString(info.id));

		dataObject.insert("operationContext", operationContextObject);
	}

	if (!isRemoved && !isAllChanged){
		dataObject.insert("itemId", QString(itemId));
	}

	QJsonDocument jsonDocument;
	jsonDocument.setObject(dataObject);
	const QByteArray data = jsonDocument.toJson(QJsonDocument::Compact);

	if (*m_dataSpaceScopedAttrPtr){
		// A local change takes the data space of the authenticated mutation. A remote
		// collection carries the same scope from its trusted upstream service.
		QByteArray sourceId;
		imtbase::TenantType sourceType = imtbase::TT_ORGANIZATION;
		const QVariantMap upstream = changeSet.GetChangeInfo("CollectionDataSpace").toMap();
		if (!upstream.isEmpty()){
			if (imtbase::TenantTypeFromString(upstream.value("type").toString(), sourceType)){
				sourceId = upstream.value("id").toByteArray();
			}
		}
		else if (const imtgql::IGqlContext* sourcePtr = imtgql::CGqlRequestContextManager::GetContext()){
			sourceId = imtgql::GetDataTenantId(*sourcePtr, sourceType);
		}

		const bool refreshOnly = *m_scopedRefreshOnlyAttrPtr;
		const imtgql::IGqlContext* localContextPtr = imtgql::CGqlRequestContextManager::GetContext();
		const bool trustedLocalUser = upstream.isEmpty() && localContextPtr != nullptr
					&& localContextPtr->GetPrincipalKind() == imtgql::IGqlContext::PK_USER;
		if (!sourceId.isEmpty() && (!refreshOnly || trustedLocalUser)){
			const QByteArray productId = trustedLocalUser ? localContextPtr->GetProductId() : QByteArray();
			const QByteArray userData = refreshOnly
						? QJsonDocument(QJsonObject{{QStringLiteral("typeOperation"), QStringLiteral("updated")}}).toJson(QJsonDocument::Compact)
						: data;
			PublishChange(userData, [sourceId, sourceType, refreshOnly, productId](const imtgql::CGqlRequest& subscriber){
				const imtgql::IGqlContext* contextPtr = subscriber.GetRequestContext();
				if (contextPtr == nullptr || contextPtr->GetPrincipalKind() != imtgql::IGqlContext::PK_USER){
					return false;
				}
				if (refreshOnly && contextPtr->GetProductId() != productId){
					return false;
				}
				imtbase::TenantType targetType = imtbase::TT_ORGANIZATION;
				return imtgql::GetDataTenantId(*contextPtr, targetType) == sourceId && targetType == sourceType;
			});

			QString sourceTypeName;
			if (imtbase::TenantTypeToString(sourceType, sourceTypeName)){
				dataObject.insert(QStringLiteral("dataSpace"), QJsonObject{
					{QStringLiteral("id"), QString::fromUtf8(sourceId)},
					{QStringLiteral("type"), sourceTypeName}});
			}
		}

		// Keep backend cache invalidation even if a background write has no source
		// space. Never forward such a change to an end user.
		PublishChange(QJsonDocument(dataObject).toJson(QJsonDocument::Compact), [](const imtgql::CGqlRequest& subscriber){
			const imtgql::IGqlContext* contextPtr = subscriber.GetRequestContext();
			return contextPtr != nullptr && contextPtr->GetPrincipalKind() == imtgql::IGqlContext::PK_SERVICE;
		});
		return;
	}

	if (!*m_tenantScopedAttrPtr){
		PublishChange(data);
		return;
	}

	if (!m_objectCollectionCompPtr.IsValid()){
		return;
	}

	const imtauth::IDocumentShareManager* sharesPtr = m_documentShareManagerModelCompPtr.IsValid()
				? dynamic_cast<const imtauth::IDocumentShareManager*>(m_documentShareManagerModelCompPtr.GetPtr())
				: nullptr;
	const auto canView = [this, sharesPtr](const imtgql::CGqlRequest& subscriber, const QByteArray& id){
		return !id.isEmpty() && HasObjectAccess(*m_objectCollectionCompPtr, sharesPtr,
					subscriber, {id}, imtauth::IDocumentShareInfo::DAL_VIEW);
	};

	if (!isRemoved && !isAllChanged && !itemId.isEmpty()){
		PublishChange(data, [canView, itemId](const imtgql::CGqlRequest& subscriber){
			return canView(subscriber, itemId);
		});
		return;
	}

	// Removed rows cannot be checked against the current list. Instead send an ID-free refresh
	// to the initiating data space and effective share recipients. Transfers also refresh the destination.
	// An unscoped background change does not get to broadcast to every tenant.
	imtbase::TenantType sourceType = imtbase::TT_ORGANIZATION;
	const imtgql::IGqlContext* sourcePtr = imtgql::CGqlRequestContextManager::GetContext();
	const QByteArray sourceTenantId = sourcePtr != nullptr ? imtgql::GetDataTenantId(*sourcePtr, sourceType) : QByteArray();
	const QByteArray refresh = QByteArrayLiteral(R"({"typeOperation":"updated"})");

	// The lists of every space show the system documents, so all of them read themselves again: the refresh names no document.
	// A removed system document stays one in the storage. If that cannot be read, a refresh too many does no harm.
	bool isSystemDocumentChanged = changeSet.GetChangeInfo(imtauth::IDocumentTenantTransfer::CN_SYSTEM_DOCUMENTS).toBool();
	if (isRemoved && !isSystemDocumentChanged){
		QByteArrayList systemObjectIds;
		isSystemDocumentChanged = !SelectSystemDocuments(*m_objectCollectionCompPtr, changedIds, systemObjectIds) || !systemObjectIds.isEmpty();
	}

	if (isSystemDocumentChanged){
		PublishChange(refresh);

		return;
	}

	PublishChange(refresh, [sourceType, sourceTenantId, changedIds, canView, isRemoved, sharesPtr](const imtgql::CGqlRequest& subscriber){
		const imtgql::IGqlContext* contextPtr = subscriber.GetRequestContext();
		if (contextPtr == nullptr){
			return false;
		}

		imtbase::TenantType targetType = imtbase::TT_ORGANIZATION;
		const QByteArray targetTenantId = imtgql::GetDataTenantId(*contextPtr, targetType);
		if (!sourceTenantId.isEmpty() && sourceType == targetType && sourceTenantId == targetTenantId){
			return true;
		}

		if (isRemoved){
			if (sharesPtr == nullptr || targetType != imtbase::TT_ORGANIZATION || targetTenantId.isEmpty() || changedIds.isEmpty()){
				return false;
			}

			istd::TDelPtr<imtauth::CTenantFilterParam> filterPtr(imtauthgql::CreateTenantFilterParam(subscriber));
			for (const QByteArray& objectId : changedIds){
				if (filterPtr.IsValid() && sharesPtr->GetEffectiveAccessLevel(objectId, *filterPtr) >= imtauth::IDocumentShareInfo::DAL_VIEW){
					return true;
				}
			}

			return false;
		}

		for (const QByteArray& objectId : changedIds){
			if (canView(subscriber, objectId)){
				return true;
			}
		}

		return false;
	});
}


void CObjectCollectionChangeNotifierComp::OnSharesUpdate(const istd::IChangeable::ChangeSet& changeSet)
{
	if (!m_requestManagerCompPtr.IsValid() || !m_objectCollectionCompPtr.IsValid()){
		return;
	}

	// Without the documents named, e.g. after the contracts changed, any shared document may be seen otherwise now
	const QByteArrayList entityIds = changeSet.GetChangeInfo(imtauth::IDocumentShareManager::CN_SHARED_ENTITIES).value<QByteArrayList>();
	if (!entityIds.isEmpty()){
		bool isOfCollection = false;
		for (const QByteArray& entityId : entityIds){
			if (m_objectCollectionCompPtr->GetElementInfo(entityId, imtbase::ICollectionInfo::EIT_NAME).isValid()){
				isOfCollection = true;
				break;
			}
		}

		if (!isOfCollection){
			return;
		}
	}

	// Every subscriber of the collection gets it, also the organizations the documents are not shared with:
	// it names no document, the lists only read themselves again
	QJsonObject dataObject;
	dataObject.insert("typeOperation", "updated");

	PublishChange(QJsonDocument(dataObject).toJson(QJsonDocument::Compact));
}


void CObjectCollectionChangeNotifierComp::PublishChange(
			const QByteArray& data,
			const std::function<bool(const imtgql::CGqlRequest&)>& isVisible)
{
	QByteArray collectionChangedCommandId;
	if (m_collectionIdAttrPtr.IsValid() && !(*m_collectionIdAttrPtr).isEmpty()){
		collectionChangedCommandId = QByteArrayLiteral("On") + *m_collectionIdAttrPtr + QByteArrayLiteral("CollectionChanged");
	}

	if (!collectionChangedCommandId.isEmpty()){
		PublishDataFiltered(collectionChangedCommandId, data, isVisible);
	}

	for (int index = 0; index < m_commandIdsAttrPtr.GetCount(); ++index){
		const QByteArray& commandId = m_commandIdsAttrPtr[index];
		if (commandId != collectionChangedCommandId){
			PublishDataFiltered(commandId, data, isVisible);
		}
	}
}


} // namespace imtservergql
