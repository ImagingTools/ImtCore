// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <icomp/CComponentBase.h>

// ImtCore includes
#include <imtbase/IObjectCollection.h>


namespace imtcache
{


/**
	Collection that is read from a cache and changed in its source.

	Everything that lists elements is read from the cache collection, since a source that is remote has no iterator and
	answers a request for a list slowly: the ids, the counts, the subsets, the sub-collections and the iterators. The data
	an iterator gives is what the cache holds of an object, which may be less than the object itself. Everything asked for
	by the id of an element, its data, its type, its name and its meta-information, is read from the source collection,
	and all changes go to it.

	A change shows up in the lists once the cache has it, so a list read right after a change may not show it yet.
	The collection does not announce changes: a client subscribes to them through a CCacheCollectionChangeNotifierComp
	on the source collection, which announces a change once the cache has it.
	\ingroup Collection
*/
class CCacheBackedCollectionComp:
			public icomp::CComponentBase,
			virtual public imtbase::IObjectCollection
{
public:
	using BaseClass = icomp::CComponentBase;

	I_BEGIN_COMPONENT(CCacheBackedCollectionComp);
		I_REGISTER_INTERFACE(imtbase::IObjectCollection);
		I_REGISTER_INTERFACE(imtbase::IObjectCollectionInfo);
		I_REGISTER_INTERFACE(imtbase::ICollectionInfo);
		I_ASSIGN(m_sourceCollectionCompPtr, "SourceCollection", "Collection that holds the data: the objects are read from it and all changes go to it", true, "SourceCollection");
		I_ASSIGN(m_cacheCollectionCompPtr, "CacheCollection", "Cache of the source: the lists, the counts and the ids of the elements are read from it", true, "CacheCollection");
	I_END_COMPONENT;

	// reimplemented (imtbase::IObjectCollection)
	virtual imtbase::IHierarchicalStructure* GetCollectionStructure() const override;
	virtual void ResetObjectIds() override;
	virtual const imtbase::IRevisionController* GetRevisionController() const override;
	virtual const imtbase::ICollectionDataController* GetDataController() const override;
	virtual int GetOperationFlags(const Id& elementId = Id()) const override;
	virtual OperationStatus GetLastOperationStatus() const override;
	virtual Id InsertNewObject(
				const QByteArray& typeId,
				const QString& name,
				const QString& description,
				const istd::IChangeable* defaultValuePtr = nullptr,
				const Id& proposedElementId = Id(),
				const idoc::IDocumentMetaInfo* dataMetaInfoPtr = nullptr,
				const idoc::IDocumentMetaInfo* elementMetaInfoPtr = nullptr,
				const imtbase::IOperationContext* operationContextPtr = nullptr) override;
	virtual bool RemoveElements(const Ids& elementIds, const imtbase::IOperationContext* operationContextPtr = nullptr) override;
	virtual bool RemoveElementSet(const iprm::IParamsSet* selectionParamsPtr = nullptr, const imtbase::IOperationContext* operationContextPtr = nullptr) override;
	virtual bool RestoreObjects(const Ids& objectIds, const imtbase::IOperationContext* operationContextPtr = nullptr) override;
	virtual bool RestoreObjectSet(const iprm::IParamsSet* selectionParamsPtr = nullptr, const imtbase::IOperationContext* operationContextPtr = nullptr) override;
	virtual const istd::IChangeable* GetObjectPtr(const Id& objectId) const override;
	virtual bool GetObjectData(const Id& objectId, DataPtr& dataPtr, const iprm::IParamsSet* dataConfigurationPtr = nullptr) const override;
	virtual bool SetObjectData(
				const Id& objectId,
				const istd::IChangeable& object,
				CompatibilityMode mode = CM_WITHOUT_REFS,
				const imtbase::IOperationContext* operationContextPtr = nullptr) override;
	virtual istd::TUniqueInterfacePtr<imtbase::IObjectCollection> CreateSubCollection(
				int offset = 0,
				int count = -1,
				const iprm::IParamsSet* selectionParamsPtr = nullptr) const override;
	virtual imtbase::IObjectCollectionIterator* CreateObjectCollectionIterator(
				const QByteArray& objectId = QByteArray(),
				int offset = 0,
				int count = -1,
				const iprm::IParamsSet* selectionParamsPtr = nullptr) const override;

	// reimplemented (imtbase::IObjectCollectionInfo)
	virtual const iprm::IOptionsList* GetObjectTypesInfo() const override;
	virtual Id GetObjectTypeId(const Id& objectId) const override;
	virtual idoc::MetaInfoPtr GetDataMetaInfo(const Id& objectId) const override;

	// reimplemented (imtbase::ICollectionInfo)
	virtual int GetElementsCount(const iprm::IParamsSet* selectionParamsPtr = nullptr, ilog::IMessageConsumer* logPtr = nullptr) const override;
	virtual Ids GetElementIds(
				int offset = 0,
				int count = -1,
				const iprm::IParamsSet* selectionParamsPtr = nullptr,
				ilog::IMessageConsumer* logPtr = nullptr) const override;
	virtual bool GetSubsetInfo(
				ICollectionInfo& subsetInfo,
				int offset = 0,
				int count = -1,
				const iprm::IParamsSet* selectionParamsPtr = nullptr,
				ilog::IMessageConsumer* logPtr = nullptr) const override;
	virtual QVariant GetElementInfo(const Id& elementId, int infoType, ilog::IMessageConsumer* logPtr = nullptr) const override;
	virtual idoc::MetaInfoPtr GetElementMetaInfo(const Id& elementId, ilog::IMessageConsumer* logPtr = nullptr) const override;
	virtual bool SetElementName(const Id& elementId, const QString& name, ilog::IMessageConsumer* logPtr = nullptr) override;
	virtual bool SetElementDescription(const Id& elementId, const QString& description, ilog::IMessageConsumer* logPtr = nullptr) override;
	virtual bool SetElementEnabled(const Id& elementId, bool isEnabled = true, ilog::IMessageConsumer* logPtr = nullptr) override;

private:
	I_REF(imtbase::IObjectCollection, m_sourceCollectionCompPtr);
	I_REF(imtbase::IObjectCollection, m_cacheCollectionCompPtr);
};


} // namespace imtcache

