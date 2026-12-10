// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>

// ACF includes
#include <iser/IVersionInfo.h>

// ImtCore includes
#include <imtbase/CObjectCollection.h>
#include <imtbase/IOperationContext.h>


namespace imtbase
{


/**
	Changelog of an operation: the changes collection of an operation context as stored with a document revision.

	The changes are imtbase::COperationDescription objects (type "OperationInfo") in an imtbase::CObjectCollection.
	They are stored as JSON, the format of iser::CJsonMemWriteArchive. The same JSON is returned in
	imtbase::IRevisionController::RevisionInfo::changes.
*/
class COperationChanges
{
public:
	/**
		Type ID of the change entries in the changes collection.
	*/
	static const QByteArray s_operationInfoTypeId;

	/**
		Check if the operation context contains changes.
	*/
	static bool HasChanges(const IOperationContext* operationContextPtr);

	/**
		Serialize the changes of the operation context to JSON. Returns an empty array if there are no changes.
	*/
	static QByteArray ToJson(const IOperationContext* operationContextPtr, const iser::IVersionInfo* versionInfoPtr = nullptr);

	/**
		Prepare a collection for the change entries: registers the factory of the entries.
	*/
	static void PrepareCollection(CObjectCollection& changesCollection);

	/**
		Read changes stored as JSON into \a changesCollection. The collection is prepared for the change entries.
	*/
	static bool FromJson(const QByteArray& json, CObjectCollection& changesCollection);
};


} // namespace imtbase


