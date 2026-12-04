// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtcache/CCacheBackedCollectionComp.h>


namespace imtcache
{


// public methods

// reimplemented (imtbase::IObjectCollection)

const imtbase::IRevisionController* CCacheBackedCollectionComp::GetRevisionController() const
{
	return m_sourceCollectionCompPtr->GetRevisionController();
}


const imtbase::ICollectionDataController* CCacheBackedCollectionComp::GetDataController() const
{
	return m_sourceCollectionCompPtr->GetDataController();
}


int CCacheBackedCollectionComp::GetOperationFlags(const Id& elementId) const
{
	return m_sourceCollectionCompPtr->GetOperationFlags(elementId);
}


imtbase::ICollectionInfo::Id CCacheBackedCollectionComp::InsertNewObject(
			const QByteArray& typeId,
			const QString& name,
			const QString& description,
			const istd::IChangeable* defaultValuePtr,
			const Id& proposedElementId,
			const idoc::IDocumentMetaInfo* dataMetaInfoPtr,
			const idoc::IDocumentMetaInfo* elementMetaInfoPtr,
			const imtbase::IOperationContext* operationContextPtr)
{
	const Id retVal = m_sourceCollectionCompPtr->InsertNewObject(
				typeId,
				name,
				description,
				defaultValuePtr,
				proposedElementId,
				dataMetaInfoPtr,
				elementMetaInfoPtr,
				operationContextPtr);
	if (!retVal.isEmpty()){
		UpdateCache();
	}

	return retVal;
}


bool CCacheBackedCollectionComp::RemoveElements(const Ids& elementIds, const imtbase::IOperationContext* operationContextPtr)
{
	const bool retVal = m_sourceCollectionCompPtr->RemoveElements(elementIds, operationContextPtr);
	if (retVal){
		UpdateCache();
	}

	return retVal;
}


bool CCacheBackedCollectionComp::RemoveElementSet(const iprm::IParamsSet* selectionParamsPtr, const imtbase::IOperationContext* operationContextPtr)
{
	const bool retVal = m_sourceCollectionCompPtr->RemoveElementSet(selectionParamsPtr, operationContextPtr);
	if (retVal){
		UpdateCache();
	}

	return retVal;
}


bool CCacheBackedCollectionComp::RestoreObjects(const Ids& objectIds, const imtbase::IOperationContext* operationContextPtr)
{
	const bool retVal = m_sourceCollectionCompPtr->RestoreObjects(objectIds, operationContextPtr);
	if (retVal){
		UpdateCache();
	}

	return retVal;
}


bool CCacheBackedCollectionComp::RestoreObjectSet(const iprm::IParamsSet* selectionParamsPtr, const imtbase::IOperationContext* operationContextPtr)
{
	const bool retVal = m_sourceCollectionCompPtr->RestoreObjectSet(selectionParamsPtr, operationContextPtr);
	if (retVal){
		UpdateCache();
	}

	return retVal;
}


const istd::IChangeable* CCacheBackedCollectionComp::GetObjectPtr(const Id& objectId) const
{
	return m_sourceCollectionCompPtr->GetObjectPtr(objectId);
}


bool CCacheBackedCollectionComp::GetObjectData(const Id& objectId, DataPtr& dataPtr, const iprm::IParamsSet* dataConfigurationPtr) const
{
	return m_sourceCollectionCompPtr->GetObjectData(objectId, dataPtr, dataConfigurationPtr);
}


bool CCacheBackedCollectionComp::SetObjectData(
			const Id& objectId,
			const istd::IChangeable& object,
			CompatibilityMode mode,
			const imtbase::IOperationContext* operationContextPtr)
{
	const bool retVal = m_sourceCollectionCompPtr->SetObjectData(objectId, object, mode, operationContextPtr);
	if (retVal){
		UpdateCache();
	}

	return retVal;
}


istd::TUniqueInterfacePtr<imtbase::IObjectCollection> CCacheBackedCollectionComp::CreateSubCollection(
			int offset,
			int count,
			const iprm::IParamsSet* selectionParamsPtr) const
{
	return m_sourceCollectionCompPtr->CreateSubCollection(offset, count, selectionParamsPtr);
}


imtbase::IObjectCollectionIterator* CCacheBackedCollectionComp::CreateObjectCollectionIterator(
			const QByteArray& objectId,
			int offset,
			int count,
			const iprm::IParamsSet* selectionParamsPtr) const
{
	return m_cacheCollectionCompPtr->CreateObjectCollectionIterator(objectId, offset, count, selectionParamsPtr);
}


// reimplemented (imtbase::IObjectCollectionInfo)

const iprm::IOptionsList* CCacheBackedCollectionComp::GetObjectTypesInfo() const
{
	return m_sourceCollectionCompPtr->GetObjectTypesInfo();
}


imtbase::ICollectionInfo::Id CCacheBackedCollectionComp::GetObjectTypeId(const Id& objectId) const
{
	return m_sourceCollectionCompPtr->GetObjectTypeId(objectId);
}


idoc::MetaInfoPtr CCacheBackedCollectionComp::GetDataMetaInfo(const Id& objectId) const
{
	return m_sourceCollectionCompPtr->GetDataMetaInfo(objectId);
}


// reimplemented (imtbase::ICollectionInfo)

int CCacheBackedCollectionComp::GetElementsCount(const iprm::IParamsSet* selectionParamsPtr, ilog::IMessageConsumer* logPtr) const
{
	return m_cacheCollectionCompPtr->GetElementsCount(selectionParamsPtr, logPtr);
}


imtbase::ICollectionInfo::Ids CCacheBackedCollectionComp::GetElementIds(
			int offset,
			int count,
			const iprm::IParamsSet* selectionParamsPtr,
			ilog::IMessageConsumer* logPtr) const
{
	return m_cacheCollectionCompPtr->GetElementIds(offset, count, selectionParamsPtr, logPtr);
}


bool CCacheBackedCollectionComp::GetSubsetInfo(
			ICollectionInfo& subsetInfo,
			int offset,
			int count,
			const iprm::IParamsSet* selectionParamsPtr,
			ilog::IMessageConsumer* logPtr) const
{
	return m_cacheCollectionCompPtr->GetSubsetInfo(subsetInfo, offset, count, selectionParamsPtr, logPtr);
}


QVariant CCacheBackedCollectionComp::GetElementInfo(const Id& elementId, int infoType, ilog::IMessageConsumer* logPtr) const
{
	return m_sourceCollectionCompPtr->GetElementInfo(elementId, infoType, logPtr);
}


idoc::MetaInfoPtr CCacheBackedCollectionComp::GetElementMetaInfo(const Id& elementId, ilog::IMessageConsumer* logPtr) const
{
	return m_sourceCollectionCompPtr->GetElementMetaInfo(elementId, logPtr);
}


bool CCacheBackedCollectionComp::SetElementName(const Id& elementId, const QString& name, ilog::IMessageConsumer* logPtr)
{
	return m_sourceCollectionCompPtr->SetElementName(elementId, name, logPtr);
}


bool CCacheBackedCollectionComp::SetElementDescription(const Id& elementId, const QString& description, ilog::IMessageConsumer* logPtr)
{
	return m_sourceCollectionCompPtr->SetElementDescription(elementId, description, logPtr);
}


bool CCacheBackedCollectionComp::SetElementEnabled(const Id& elementId, bool isEnabled, ilog::IMessageConsumer* logPtr)
{
	return m_sourceCollectionCompPtr->SetElementEnabled(elementId, isEnabled, logPtr);
}


// private methods

void CCacheBackedCollectionComp::UpdateCache() const
{
	if (m_cacheUpdateControllerCompPtr.IsValid()){
		m_cacheUpdateControllerCompPtr->Update(ICacheUpdateController::UM_INCREMENTAL);
	}
}


} // namespace imtcache


