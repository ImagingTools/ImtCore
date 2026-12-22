// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QList>

// ACF includes
#include <istd/TDelPtr.h>
#include <iprm/CParamsSet.h>
#include <ilog/CMessageContainer.h>

// ImtCore includes
#include <imtbase/IObjectCollection.h>
#include <imtbase/IObjectCollectionIterator.h>
#include <imtbase/CComplexCollectionFilter.h>
#include <imtbase/imtbase.h>
#include <imtdb/ISqlDatabaseObjectCollection.h>


namespace imtauth
{


/**
	Selections of the organization collections by their columns, so a lookup reads its candidates instead of every element.
	A collection that does not know the filter returns every id, so the caller still verifies the loaded objects.
*/
namespace CollectionSelection
{


typedef imtbase::IComplexCollectionFilter::FilterExpression FilterExpression;
typedef imtbase::IComplexCollectionFilter::FieldFilter FieldFilter;


inline FilterExpression ColumnEquals(const QByteArray& columnId, const QByteArray& value)
{
	FilterExpression retVal;
	retVal.fieldFilters << FieldFilter(columnId, QString::fromUtf8(value));

	return retVal;
}


inline FilterExpression AnyColumnEquals(const QByteArray& firstColumnId, const QByteArray& secondColumnId, const QByteArray& value)
{
	FilterExpression retVal = ColumnEquals(firstColumnId, value);
	retVal.fieldFilters << FieldFilter(secondColumnId, QString::fromUtf8(value));
	retVal.logicalOperation = imtbase::IComplexCollectionFilter::LO_OR;

	return retVal;
}


inline FilterExpression PairInEitherOrder(const QByteArray& firstColumnId, const QByteArray& secondColumnId, const QByteArray& firstValue, const QByteArray& secondValue)
{
	FilterExpression direct = ColumnEquals(firstColumnId, firstValue);
	direct.fieldFilters << FieldFilter(secondColumnId, QString::fromUtf8(secondValue));

	FilterExpression reversed = ColumnEquals(firstColumnId, secondValue);
	reversed.fieldFilters << FieldFilter(secondColumnId, QString::fromUtf8(firstValue));

	FilterExpression retVal;
	retVal.filterExpressions << direct << reversed;
	retVal.logicalOperation = imtbase::IComplexCollectionFilter::LO_OR;

	return retVal;
}


inline bool CanMatch(const FilterExpression& filterExpression, const QByteArrayList& textColumnIds)
{
	QList<FilterExpression> expressions{filterExpression};
	while (!expressions.isEmpty()){
		const FilterExpression expression = expressions.takeLast();
		for (const FieldFilter& fieldFilter : expression.fieldFilters){
			if (!textColumnIds.contains(fieldFilter.fieldId) && !imtbase::isValidUuid(fieldFilter.filterValue.toString().toUtf8())){
				return false;
			}
		}
		for (const FilterExpression& nested : expression.filterExpressions){
			expressions << nested;
		}
	}

	return true;
}


/**
	Ids of the elements whose columns match the expression.
	\param textColumnIds	The columns of the expression that hold text; all others hold UUIDs, and another value there matches no row
							(in a filter it would be an SQL error).
	\param isReadPtr		[optional] False when the collection reported an error, so an empty result is not a selection of nothing.
*/
inline QByteArrayList SelectIds(
			const imtbase::IObjectCollection& collection,
			const FilterExpression& filterExpression,
			const QByteArrayList& textColumnIds = QByteArrayList(),
			bool* isReadPtr = nullptr)
{
	if (isReadPtr != nullptr){
		*isReadPtr = true;
	}

	if (!CanMatch(filterExpression, textColumnIds)){
		return QByteArrayList();
	}

	imtbase::CComplexCollectionFilter complexFilter;
	complexFilter.SetFilterExpression(filterExpression);

	iprm::CParamsSet filterParams;
	filterParams.SetEditableParameter("ComplexFilter", &complexFilter);

	ilog::CMessageContainer readErrors;
	const QByteArrayList retVal = collection.GetElementIds(0, -1, &filterParams, &readErrors);
	if (isReadPtr != nullptr && readErrors.GetWorstCategory() >= istd::IInformationProvider::IC_ERROR){
		*isReadPtr = false;
	}

	return retVal;
}


/**
	Read the candidates of an exact column selection with one iterator query when supported.
	The visitor still verifies the actual object fields; a collection may ignore the filter.
	\param textColumnIds	The columns of the expression that hold text, as for SelectIds().
	Return false if the selection, reading an object, or visiting it fails.
*/
template <typename Visitor>
bool ReadObjects(const imtbase::IObjectCollection& collection, const FilterExpression& expression, Visitor visit, const QByteArrayList& textColumnIds = QByteArrayList())
{
	if (!CanMatch(expression, textColumnIds)){
		return true;
	}

	bool isRead = true;
	// Base collection iterators may ignore selection parameters even when GetElementIds filters.
	if (dynamic_cast<const imtdb::ISqlDatabaseObjectCollection*>(&collection) != nullptr){
		imtbase::CComplexCollectionFilter complexFilter;
		complexFilter.SetFilterExpression(expression);
		iprm::CParamsSet filterParams;
		filterParams.SetEditableParameter("ComplexFilter", &complexFilter);

		istd::TDelPtr<imtbase::IObjectCollectionIterator> iteratorPtr(
					collection.CreateObjectCollectionIterator(QByteArray(), 0, -1, &filterParams));
		if (!iteratorPtr.IsValid()){
			return false;
		}

		// An unpaged SQL iterator reports a failed fetch with a negative count.
		if (iteratorPtr->GetElementsCount() < 0){
			return false;
		}

		while (iteratorPtr->Next()){
			imtbase::IObjectCollection::DataPtr dataPtr;
			const QByteArray id = iteratorPtr->GetObjectId();
			if (id.isEmpty() || !iteratorPtr->GetObjectData(dataPtr) || !visit(id, dataPtr)){
				isRead = false;
			}
		}

		return isRead;
	}

	// Keep the filtered ID lookup for other collections.
	for (const QByteArray& id : SelectIds(collection, expression, textColumnIds, &isRead)){
		imtbase::IObjectCollection::DataPtr dataPtr;
		if (!collection.GetObjectData(id, dataPtr) || !visit(id, dataPtr)){
			isRead = false;
		}
	}

	return isRead;
}


/**
	Read the objects of the IDs with one iterator query for each portion of \a portionSize IDs in an SQL collection, by
	the column "Id"; another collection reads its objects one at a time. An object that is not found is not visited.
	Return false if a selection, reading an object, or visiting it fails.
*/
template <typename Visitor>
bool ReadObjectsByIds(const imtbase::IObjectCollection& collection, const QByteArrayList& ids, int portionSize, Visitor visit)
{
	bool isRead = true;
	if (dynamic_cast<const imtdb::ISqlDatabaseObjectCollection*>(&collection) == nullptr){
		for (const QByteArray& id : ids){
			imtbase::IObjectCollection::DataPtr dataPtr;
			if (!id.isEmpty() && collection.GetObjectData(id, dataPtr) && !visit(id, dataPtr)){
				isRead = false;
			}
		}

		return isRead;
	}

	for (qsizetype offset = 0; offset < ids.size(); offset += qMax(1, portionSize)){
		FilterExpression selection;
		selection.logicalOperation = imtbase::IComplexCollectionFilter::LO_OR;
		for (const QByteArray& id : ids.mid(offset, qMax(1, portionSize))){
			if (!id.isEmpty()){
				selection.fieldFilters << FieldFilter(QByteArrayLiteral("Id"), QString::fromUtf8(id));
			}
		}

		if (!selection.fieldFilters.isEmpty()){
			isRead = ReadObjects(collection, selection, visit, {QByteArrayLiteral("Id")}) && isRead;
		}
	}

	return isRead;
}

} // namespace CollectionSelection


} // namespace imtauth


