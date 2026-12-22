// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// ACF includes
#include <ilog/CMessageContainer.h>

// ImtCore includes
#include <imtbase/IObjectCollection.h>
#include <imtbase/IObjectCollectionIterator.h>
#include <imtdb/ISqlDatabaseObjectCollection.h>


namespace imtlicgql
{


template <typename Visitor>
bool ReadCatalog(const imtbase::IObjectCollection& collection, const iprm::IParamsSet& params, Visitor visit)
{
	std::unique_ptr<imtbase::IObjectCollectionIterator> iteratorPtr(
				collection.CreateObjectCollectionIterator(QByteArray(), 0, -1, &params));
	if (iteratorPtr){
		const int count = iteratorPtr->GetElementsCount();
		if (count < 0){
			return false;
		}

		int rows = 0;
		while (iteratorPtr->Next()){
			imtbase::IObjectCollection::DataPtr dataPtr;
			const QByteArray id = iteratorPtr->GetObjectId();
			if (id.isEmpty() || !iteratorPtr->GetObjectData(dataPtr) || !visit(id, dataPtr)){
				return false;
			}

			++rows;
		}

		return rows == count;
	}

	// A SQL collection implements iterators. A null result here means its query failed.
	if (dynamic_cast<const imtdb::ISqlDatabaseObjectCollection*>(&collection) != nullptr){
		return false;
	}

	// Remote collections may only support a filtered ID selection and point reads.
	ilog::CMessageContainer errors;
	const auto ids = collection.GetElementIds(0, -1, &params, &errors);
	if (errors.GetWorstCategory() >= istd::IInformationProvider::IC_ERROR){
		return false;
	}

	for (const QByteArray& id : ids){
		imtbase::IObjectCollection::DataPtr dataPtr;
		if (id.isEmpty() || !collection.GetObjectData(id, dataPtr) || !visit(id, dataPtr)){
			return false;
		}
	}

	return true;
}


} // namespace imtlicgql
