// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QSet>

// ACF includes
#include <ilog/CMessage.h>
#include <iprm/TParamsPtr.h>
#include <idoc/CStandardDocumentMetaInfo.h>

// ImtCore includes
#include <imtbase/IComplexCollectionFilter.h>
#include <imtbase/IObjectCollectionIterator.h>
#include <imtbase/imtbase.h>
#include <imtcol/IDocumentCollectionFilter.h>
#include <imtcol/IObjectIdFilter.h>
#include <imtcol/IObjectTypeIdFilter.h>


namespace imtbase
{


template <class Base>
class TFilterableCollectionWrap: public Base
{
public:
	typedef Base BaseClass;

	// pseudo-reimplemented (ICollectionInfo)
	virtual int GetElementsCount(
				const iprm::IParamsSet* selectionParamPtr = nullptr,
				ilog::IMessageConsumer* logPtr = nullptr) const override;
	virtual ICollectionInfo::Ids GetElementIds(
			int offset = 0,
			int count = -1,
			const iprm::IParamsSet* selectionParamsPtr = nullptr,
			ilog::IMessageConsumer* logPtr = nullptr) const override;

	// pseudo-reimplemented (IObjectCollection)
	virtual imtbase::IObjectCollectionIterator* CreateObjectCollectionIterator(
				const QByteArray& objectId = QByteArray(),
				int offset = 0,
				int count = -1,
				const iprm::IParamsSet* selectionParamsPtr = nullptr) const override;

protected:
	/**
		Tells whether a selection with \a selectionParams is made, and logs to \a logPtr why it is not. A selection with the
		parameter of a set operation IDocumentCollectionFilter::SET_OPERATION_PARAM_ID is not made: the collection in memory
		takes no set operations. A selection with a parameter of another type than the collection reads under its ID is not
		made either: without its condition it would take more objects.
	*/
	bool IsSelectionMade(const iprm::IParamsSet& selectionParams, ilog::IMessageConsumer* logPtr) const;
	virtual ICollectionInfo::Ids GetFilteredElementIds(const iprm::IParamsSet& filterParams) const;
	virtual ICollectionInfo::Ids GetSortedElementIds(
				const ICollectionInfo::Ids filteredIds,
				const iprm::IParamsSet& filterParams) const;
	virtual bool IsAcceptedByFilter(const QByteArray& objectId, const iprm::IParamsSet& filterParams) const;

	class FilteredCollectionIterator: virtual public IObjectCollectionIterator
	{
	public:
		FilteredCollectionIterator(const TFilterableCollectionWrap& parent, const ICollectionInfo::Ids& ids, int elementsCount)
			:m_parent(parent),
			m_ids(ids),
			m_elementsCount(elementsCount),
			m_index(-1)
		{
		}

		// reimplemented (IObjectCollectionIterator)
		virtual bool Next() const override
		{
			if (m_index < m_ids.count() - 1){
				m_index++;

				return true;
			}

			return false;
		}

		virtual bool Previous() const override
		{
			if (m_index > 0){
				m_index--;

				return true;
			}

			return false;
		}

		virtual QByteArray GetObjectId() const override
		{
			return IsValid() ? m_ids[m_index] : QByteArray();
		}

		virtual QByteArray GetObjectTypeId() const override
		{
			return IsValid() ? m_parent.GetObjectTypeId(m_ids[m_index]) : QByteArray();
		}

		virtual bool GetObjectData(IObjectCollection::DataPtr& dataPtr) const override
		{
			return IsValid() && m_parent.GetObjectData(m_ids[m_index], dataPtr);
		}

		virtual idoc::MetaInfoPtr GetDataMetaInfo() const override
		{
			return IsValid() ? m_parent.GetDataMetaInfo(m_ids[m_index]) : idoc::MetaInfoPtr();
		}

		virtual int GetElementsCount() const override
		{
			return m_elementsCount;
		}

		virtual idoc::MetaInfoPtr GetCollectionMetaInfo() const override
		{
			return IsValid() ? m_parent.GetElementMetaInfo(m_ids[m_index]) : idoc::MetaInfoPtr();
		}

		virtual QVariant GetElementInfo(int infoType) const override
		{
			return IsValid() ? m_parent.GetElementInfo(m_ids[m_index], infoType) : QVariant();
		}

		virtual QVariant GetElementInfo(QByteArray /*infoId*/) const override
		{
			return QVariant();
		}

	private:
		bool IsValid() const
		{
			return m_index >= 0 && m_index < m_ids.count();
		}

	private:
		const TFilterableCollectionWrap& m_parent;
		ICollectionInfo::Ids m_ids;
		int m_elementsCount;
		mutable int m_index;
	};
};


// reimplemented (ICollectionInfo)

template <class Base>
int TFilterableCollectionWrap<Base>::GetElementsCount(const iprm::IParamsSet* selectionParamPtr, ilog::IMessageConsumer* logPtr) const
{
	if (selectionParamPtr != nullptr){
		return IsSelectionMade(*selectionParamPtr, logPtr) ? GetFilteredElementIds(*selectionParamPtr).count() : 0;
	}

	return BaseClass::GetElementsCount(selectionParamPtr, logPtr);
}


template <class Base>
ICollectionInfo::Ids TFilterableCollectionWrap<Base>::GetElementIds(
			int offset,
			int count,
			const iprm::IParamsSet* selectionParamPtr,
			ilog::IMessageConsumer* logPtr) const
{
	ICollectionInfo::Ids retVal;

	Q_ASSERT(offset >= 0);

	if (selectionParamPtr != nullptr){
		if (!IsSelectionMade(*selectionParamPtr, logPtr)){
			return retVal;
		}

		ICollectionInfo::Ids filteredIds = GetFilteredElementIds(*selectionParamPtr);
		ICollectionInfo::Ids sortedIds = GetSortedElementIds(filteredIds, *selectionParamPtr);
		int objectsCount = count >= 0 ? qMin(count, sortedIds.count()) : sortedIds.count();
		if ((sortedIds.count() - offset - objectsCount) < 0){
			for (int i = offset; i < sortedIds.count(); i++){
				retVal.push_back(sortedIds[i]);
			}
		}
		else{
			int countIds = offset + objectsCount;
			for (int i = offset; i < countIds; i++){
			retVal.push_back(sortedIds[i]);
		}
	}
	}
	else {
		retVal = BaseClass::GetElementIds(offset, count, selectionParamPtr, logPtr);
	}

	return retVal;
}


// pseudo-reimplemented (IObjectCollection)

template <class Base>
imtbase::IObjectCollectionIterator* TFilterableCollectionWrap<Base>::CreateObjectCollectionIterator(
			const QByteArray& /*objectId*/,
			int offset,
			int count,
			const iprm::IParamsSet* selectionParamsPtr) const
{
	// The base iterator ignores offset, count and filters, so iterate over the ids this wrapper selects.
	return new FilteredCollectionIterator(
				*this,
				GetElementIds(offset, count, selectionParamsPtr),
				GetElementsCount(selectionParamsPtr));
}


// protected methods

template <class Base>
bool TFilterableCollectionWrap<Base>::IsSelectionMade(const iprm::IParamsSet& selectionParams, ilog::IMessageConsumer* logPtr) const
{
	QString errorText;
	if (selectionParams.GetParameter(imtcol::IDocumentCollectionFilter::SET_OPERATION_PARAM_ID) != nullptr){
		errorText = QStringLiteral("The collection makes no set operation of the selection.");
	}
	else if (HasParameterOfAnotherType<imtcol::IObjectIdFilter>(selectionParams, imtcol::IObjectIdFilter::PARAM_ID)
				|| HasParameterOfAnotherType<imtcol::IObjectTypeIdFilter>(selectionParams, QByteArrayLiteral("ObjectTypeIdFilter"))
				|| HasParameterOfAnotherType<IComplexCollectionFilter>(selectionParams, QByteArrayLiteral("ComplexFilter")))
	{
		errorText = QStringLiteral("A selection parameter is of another type than the collection reads.");
	}

	if (errorText.isEmpty()){
		return true;
	}

	if (logPtr != nullptr){
		logPtr->AddMessage(ilog::IMessageConsumer::MessagePtr(new ilog::CMessage(
					istd::IInformationProvider::IC_ERROR,
					0,
					errorText,
					QStringLiteral("TFilterableCollectionWrap"))));
	}

	return false;
}


template <class Base>
ICollectionInfo::Ids TFilterableCollectionWrap<Base>::GetFilteredElementIds(const iprm::IParamsSet& filterParams) const
{
	ICollectionInfo::Ids retVal;

	// The IDs of the filter are looked up in a set made once, not in its list for every object.
	iprm::TParamsPtr<imtcol::IObjectIdFilter> objectIdFilterPtr(&filterParams, imtcol::IObjectIdFilter::PARAM_ID, false);
	const bool isIdFiltered = objectIdFilterPtr.IsValid();
	const bool isIn = isIdFiltered && objectIdFilterPtr->GetConditionType() == imtcol::IObjectIdFilter::CT_IN;
	QSet<QByteArray> listedIds;
	if (isIdFiltered){
		const QByteArrayList objectIds = objectIdFilterPtr->GetObjectIds();
		listedIds = QSet<QByteArray>(objectIds.cbegin(), objectIds.cend());
	}

	const ICollectionInfo::Ids elementIds = GetElementIds();
	for (const QByteArray& id : elementIds){
		if (isIdFiltered && listedIds.contains(id) != isIn){
			continue;
		}

		if (IsAcceptedByFilter(id, filterParams)){
			retVal.push_back(id);
		}
	}

	return retVal;
}


template <class Base>
ICollectionInfo::Ids TFilterableCollectionWrap<Base>::GetSortedElementIds(
			const ICollectionInfo::Ids filteredIds,
			const iprm::IParamsSet& filterParams) const
{
	ICollectionInfo::Ids retVal;
	iprm::TParamsPtr<IComplexCollectionFilter> filterParamPtr(&filterParams, QByteArrayLiteral("ComplexFilter"), false);
	if (filterParamPtr.IsValid()){
		// The first sorting field sorts the elements
		IComplexCollectionFilter::SortingOrder sortingOrder = IComplexCollectionFilter::SO_NO_ORDER;
		QByteArrayList relatedIds;
		for (const IComplexCollectionFilter::FieldInfo& fieldInfo : filterParamPtr->GetFields()){
			if ((fieldInfo.metaInfo.flags & IComplexCollectionFilter::SO_SORT) && (fieldInfo.metaInfo.sortingOrder != IComplexCollectionFilter::SO_NO_ORDER)){
				sortingOrder = fieldInfo.metaInfo.sortingOrder;
				relatedIds << fieldInfo.id;

				break;
			}
		}

		if (!relatedIds.isEmpty()){
			QList<QPair<QString, QByteArray>> listObjects;
			for (int i = 0; i < filteredIds.count(); i++){
				QByteArray objectId = filteredIds[i];

				idoc::MetaInfoPtr metaInfoPtr;
				if (relatedIds.contains("Name")){
					QString metaInfoValue = BaseClass::GetElementInfo(objectId, ICollectionInfo::EIT_NAME).toString();
					QPair<QString, QByteArray> objectPair = {metaInfoValue, objectId};
					listObjects.append(objectPair);
				}
				else if (relatedIds.contains("Description")){
					QString metaInfoValue = BaseClass::GetElementInfo(objectId, ICollectionInfo::EIT_DESCRIPTION).toString();
					QPair<QString, QByteArray> objectPair = {metaInfoValue, objectId};
					listObjects.append(objectPair);
				}
				else{
					metaInfoPtr = BaseClass::GetDataMetaInfo(objectId);
					if (metaInfoPtr.IsValid()){
						idoc::IDocumentMetaInfo::MetaInfoTypes metaInfoTypes = metaInfoPtr->GetMetaInfoTypes();
						for (int type : metaInfoTypes){
							QByteArray metaInfoId = metaInfoPtr->GetMetaInfoId(type);
							if (relatedIds[0] == metaInfoId){
								QString objectName = metaInfoPtr->GetMetaInfo(type).toString();
								QPair<QString, QByteArray> objectPair = {objectName, objectId};
								listObjects.append(objectPair);
								break;
							}
						}
					}

					idoc::MetaInfoPtr collectionItemMetaInfoPtr = BaseClass::GetElementMetaInfo(objectId);
					if (collectionItemMetaInfoPtr.IsValid()){
						idoc::IDocumentMetaInfo::MetaInfoTypes metaInfoTypes = collectionItemMetaInfoPtr->GetMetaInfoTypes();

						for (int type : metaInfoTypes){
							QByteArray metaInfoId = collectionItemMetaInfoPtr->GetMetaInfoId(type);
							if (relatedIds[0] == metaInfoId){
								QString objectName = collectionItemMetaInfoPtr->GetMetaInfo(type).toString();
								QPair<QString, QByteArray> objectPair = { objectName, objectId };
								listObjects.append(objectPair);
							}
						}
					}
				}
			}
			if (!listObjects.isEmpty()){
				if (sortingOrder == IComplexCollectionFilter::SO_ASC){
					std::sort(listObjects.begin(), listObjects.end(), [](const QPair<QString, QByteArray> &a, const QPair<QString, QByteArray> &b){
						if(a.first.isEmpty()) {
							return true;
						}
						if (b.first.isEmpty()) {
							return false;
						}
						if (a.first.toUpper() == b.first.toUpper()) {
							return a.first > b.first;
						}
						return a.first.toUpper() < b.first.toUpper();
					});
				}
				else{
					std::sort(listObjects.rbegin(), listObjects.rend(), [](const QPair<QString, QByteArray> &a, const QPair<QString, QByteArray> &b){
						if(a.first.isEmpty()) {
							return true;
						}
						if (b.first.isEmpty()) {
							return false;
						}
						if (a.first.toUpper() == b.first.toUpper()) {
							return a.first > b.first;
						}
						return a.first.toUpper() < b.first.toUpper();
					});
				}
				for(int index = 0; index < listObjects.count(); index++){
					retVal.append(listObjects[index].second);
				}
				return retVal;
			}
		}
		else{
			return filteredIds;
		}
	}
	else{
		return filteredIds;
	}
	return filteredIds;
}


template <class Base>
bool TFilterableCollectionWrap<Base>::IsAcceptedByFilter(const QByteArray& objectId, const iprm::IParamsSet& filterParams) const
{
	iprm::TParamsPtr<imtcol::IObjectTypeIdFilter> objectTypeIdFilterPtr(&filterParams, QByteArrayLiteral("ObjectTypeIdFilter"), false);
	if (objectTypeIdFilterPtr.IsValid()){
		QByteArray allowedTypeId = objectTypeIdFilterPtr->GetObjectTypeId();
		if (!allowedTypeId.isEmpty()){
			QByteArray typeId = BaseClass::GetObjectTypeId(objectId);
			if (typeId != allowedTypeId){
				return false;
			}
		}
	}

	iprm::TParamsPtr<IComplexCollectionFilter> filterParamPtr(&filterParams, QByteArrayLiteral("ComplexFilter"), false);
	if (filterParamPtr.IsValid()){
		QString textFilter = filterParamPtr->GetTextFilter();
		if (textFilter.isEmpty()){
			return true;
		}

		QByteArrayList relatedIds;
		for (const IComplexCollectionFilter::FieldInfo& fieldInfo : filterParamPtr->GetFields()){
			if (fieldInfo.metaInfo.flags & IComplexCollectionFilter::SO_TEXT_FILTER){
				relatedIds << fieldInfo.id;
			}
		}

		if (relatedIds.isEmpty()){
			return true;
		}

		idoc::MetaInfoPtr dataMetaInfoPtr = BaseClass::GetDataMetaInfo(objectId);
		if (dataMetaInfoPtr.IsValid()){
			idoc::IDocumentMetaInfo::MetaInfoTypes metaInfoTypes = dataMetaInfoPtr->GetMetaInfoTypes();

			for (int type : metaInfoTypes){
				QByteArray metaInfoId = dataMetaInfoPtr->GetMetaInfoId(type);
				if (relatedIds.contains(metaInfoId)){
					QString metaInfoValue = dataMetaInfoPtr->GetMetaInfo(type).toString();
					if (metaInfoValue.contains(textFilter, Qt::CaseInsensitive)){
						return true;
					}
				}
			}
		}

		idoc::MetaInfoPtr elementMetaInfoPtr = BaseClass::GetElementMetaInfo(objectId);
		if (elementMetaInfoPtr.IsValid()){
			idoc::IDocumentMetaInfo::MetaInfoTypes metaInfoTypes = elementMetaInfoPtr->GetMetaInfoTypes();

			for (int type : metaInfoTypes){
				QByteArray metaInfoId = elementMetaInfoPtr->GetMetaInfoId(type);
				if (relatedIds.contains(metaInfoId)){
					QString metaInfoValue = elementMetaInfoPtr->GetMetaInfo(type).toString();
					if (metaInfoValue.contains(textFilter, Qt::CaseInsensitive)){
						return true;
					}
				}
			}
		}

		if (relatedIds.contains("Name")){
			QString metaInfoValue = BaseClass::GetElementInfo(objectId, ICollectionInfo::EIT_NAME).toString();
			if (metaInfoValue.contains(textFilter, Qt::CaseInsensitive)){
				return true;
			}
		}

		return false;
	}

	return true;
}


} // namespace imtbase


