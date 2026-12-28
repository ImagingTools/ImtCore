// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QHash>
#include <QtCore/QSet>

// ACF includes
#include <istd/TInterfacePtr.h>
#include <iprm/CParamsSet.h>

// ImtCore includes
#include <imtbase/IObjectCollection.h>
#include <imtbase/IObjectCollectionIterator.h>
#include <imtcol/CObjectIdFilter.h>


namespace imtcol
{


/**
	Read the objects of the element IDs (as GetElementIds() returns them) in portions, each with one query of an SQL collection.
	An object that is missing in the result was not found or could not be read. The repository may ignore an ID filter: a row outside
	the requested IDs is never deserialized.
*/
inline QHash<QByteArray, imtbase::IObjectCollection::DataPtr> ReadObjectsById(
			const imtbase::IObjectCollection& collection,
			const QByteArrayList& ids)
{
	QHash<QByteArray, imtbase::IObjectCollection::DataPtr> result;
	constexpr qsizetype batchSize = 128;
	for (qsizetype offset = 0; offset < ids.size(); offset += batchSize){
		const QByteArrayList batch = ids.mid(offset, batchSize);
		QSet<QByteArray> pendingIds(batch.cbegin(), batch.cend());

		imtcol::CObjectIdFilter idFilter;
		idFilter.SetObjectIds(batch);

		iprm::CParamsSet filterParams;
		filterParams.SetEditableParameter(imtcol::IObjectIdFilter::PARAM_ID, &idFilter);

		istd::TUniqueInterfacePtr<imtbase::IObjectCollectionIterator> iteratorPtr =
					collection.CreateObjectCollectionIterator(QByteArray(), 0, -1, &filterParams);
		if (!iteratorPtr.IsValid()){
			// A collection can support point reads without supporting iteration.
			for (const QByteArray& id : batch){
				imtbase::IObjectCollection::DataPtr dataPtr;
				if (collection.GetObjectData(id, dataPtr) && dataPtr.IsValid()){
					result.insert(id, dataPtr);
				}
			}
			continue;
		}
		if (iteratorPtr->GetElementsCount() < 0){
			continue;
		}

		while (!pendingIds.isEmpty() && iteratorPtr->Next()){
			const QByteArray id = iteratorPtr->GetObjectId();
			if (!pendingIds.remove(id)){
				continue;
			}

			imtbase::IObjectCollection::DataPtr dataPtr;
			if (iteratorPtr->GetObjectData(dataPtr) && dataPtr.IsValid()){
				result.insert(id, dataPtr);
			}
		}
	}

	return result;
}


} // namespace imtcol
