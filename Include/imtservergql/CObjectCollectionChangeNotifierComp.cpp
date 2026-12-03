// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtservergql/CObjectCollectionChangeNotifierComp.h>


// Qt includes
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

// ImtCore includes
#include <imtbase/IOperationContext.h>
#include <imtauth/IDocumentShareManager.h>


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
		// The whole collection changed, no single element is named: the lists read themselves again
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

	PublishChange(data);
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


void CObjectCollectionChangeNotifierComp::PublishChange(const QByteArray& data)
{
	QByteArray collectionChangedCommandId;
	if (m_collectionIdAttrPtr.IsValid() && !(*m_collectionIdAttrPtr).isEmpty()){
		collectionChangedCommandId = QByteArrayLiteral("On") + *m_collectionIdAttrPtr + QByteArrayLiteral("CollectionChanged");
	}

	if (!collectionChangedCommandId.isEmpty()){
		PublishData(collectionChangedCommandId, data);
	}

	for (int index = 0; index < m_commandIdsAttrPtr.GetCount(); ++index){
		const QByteArray& commandId = m_commandIdsAttrPtr[index];
		if (commandId != collectionChangedCommandId){
			PublishData(commandId, data);
		}
	}
}


} // namespace imtservergql
