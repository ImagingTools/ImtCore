// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtbase/ICollectionFilter.h>
#include <imtbase/IComplexCollectionFilter.h>


namespace imtbase
{


class CComplexCollectionFilterHelper
{
public:
	/**
		Adds the text filter and the sorting of \a collectionFilter to \a filter: the filtering info ids become the text filter
		fields and the first sorting info id becomes a sorting field. The fields that \a filter has already keep their flags,
		so a filter that a controller prepared is extended and not replaced. The object type id of \a collectionFilter is not
		taken over: a selection gets it with the "ObjectTypeIdFilter" parameter.
	*/
	static void AddCollectionFilter(IComplexCollectionFilter& filter, const ICollectionFilter& collectionFilter);
	static IComplexCollectionFilter::SortingOrder GetSortingOrder(const IComplexCollectionFilter& filter, const QByteArrayList& fieldIds);
	static void SetSortingOrder(IComplexCollectionFilter& filter, const QByteArrayList& fieldIds, IComplexCollectionFilter::SortingOrder order);

	static QSet<QByteArray> GetSortingFieldIds(const IComplexCollectionFilter& filter);
	static QSet<QByteArray> GetFilteringFieldIds(const IComplexCollectionFilter::FilterExpression& filter);

	static QString GetTextFilter(const imtbase::IComplexCollectionFilter::FilterExpression& filter);
	static void SetTextFilter(imtbase::IComplexCollectionFilter& filter, const QByteArrayList& fieldIds, const QString& text);

	static void FillTextFilter(imtbase::IComplexCollectionFilter::FilterExpression& groupFilter, const QByteArrayList& fieldIds, const QString& text);

private:
	static IComplexCollectionFilter::FieldInfo& GetOrAddFieldInfo(IComplexCollectionFilter::Fields& fields, const QByteArray& fieldId);
};


}// namespace imtbase


