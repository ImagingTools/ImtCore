// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtqml/CQmlObjectCollectionComp.h>


// ImtCore includes
#include <imtbase/CCollectionFilter.h>
#include <imtbase/CComplexCollectionFilter.h>
#include <imtbase/CComplexCollectionFilterHelper.h>
#include <imtbase/CTreeItemModel.h>


namespace imtqml
{


// private methods

iprm::CParamsSet* CQmlObjectCollectionComp::GetFilters(QString filterParams)
{
	if (!filterParams.isEmpty()){
		imtbase::CCollectionFilter collectionFilter;
		iprm::CParamsSet* filters = new iprm::CParamsSet();
		QByteArray filterBA = filterParams.toUtf8();
		imtbase::CTreeItemModel generalModel;
		generalModel.CreateFromJson(filterBA);
		imtbase::CTreeItemModel* filterModel = generalModel.GetTreeItemModel("FilterIds");
		if (filterModel != nullptr){
			QByteArrayList filteringInfoIds;
			for (int i = 0; i < filterModel->GetItemsCount(); i++){
				QByteArray headerId = filterModel->GetData("Id", i).toByteArray();
				if (!headerId.isEmpty()){
					filteringInfoIds << headerId;
				}
			}
			collectionFilter.SetFilteringInfoIds(filteringInfoIds);
		}
		QString filterText = generalModel.GetData("TextFilter").toString();
		if (!filterText.isEmpty()){
			collectionFilter.SetTextFilter(filterText);
		}
		imtbase::CTreeItemModel* sortModel = generalModel.GetTreeItemModel("Sort");
		if (sortModel != nullptr){
			QByteArray headerId = sortModel->GetData("HeaderId").toByteArray();
			QByteArray sortOrder = sortModel->GetData("SortOrder").toByteArray();
			if (!headerId.isEmpty() && !sortOrder.isEmpty()){
				collectionFilter.SetSortingOrder(sortOrder == "ASC" ? imtbase::ICollectionFilter::SO_ASC : imtbase::ICollectionFilter::SO_DESC);
				collectionFilter.SetSortingInfoIds(QByteArrayList() << headerId);
			}
		}
		imtbase::CComplexCollectionFilter* complexFilterPtr = new imtbase::CComplexCollectionFilter();
		imtbase::CComplexCollectionFilterHelper::AddCollectionFilter(*complexFilterPtr, collectionFilter);
		filters->SetEditableParameter(QByteArrayLiteral("ComplexFilter"), complexFilterPtr, true);

		return filters;
	}
	return new iprm::CParamsSet();
}


int CQmlObjectCollectionComp::GetElementsCount(QString filterParams)
{
	if (m_objectCollectionCompPtr.IsValid()){
		if (!filterParams.isEmpty()){
			iprm::CParamsSet* filters = GetFilters(filterParams);
			return m_objectCollectionCompPtr->GetElementsCount(filters);
		}
		else{
			return m_objectCollectionCompPtr->GetElementsCount();
		}

	}
	return 0;
}


imtqml::CQmlObjectCollectionIterator* CQmlObjectCollectionComp::CreateObjectCollectionIterator(int offset, int count, QString selectionParams)
{
	if (m_objectCollectionCompPtr.IsValid()){
		iprm::CParamsSet* filters = new iprm::CParamsSet();
		if (!selectionParams.isEmpty()){
			filters = GetFilters(selectionParams);
		}
		imtbase::IObjectCollectionIterator* iterator = m_objectCollectionCompPtr->CreateObjectCollectionIterator(QByteArray(), offset, count, filters);
		if (iterator != nullptr){
			return new CQmlObjectCollectionIterator(iterator);
		}
	}

	return nullptr;
}


}


