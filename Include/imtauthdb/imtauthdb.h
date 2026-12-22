// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>
#include <QtCore/QStringList>

// ACF includes
#include <iprm/CParamsSet.h>
#include <iprm/TParamsPtr.h>

// ImtCore includes
#include <imtauth/ContractState.h>
#include <imtbase/COperationContext.h>
#include <imtbase/COperationDescription.h>
#include <imtbase/IObjectCollection.h>
#include <imtbase/IObjectCollectionIterator.h>
#include <imtcol/CDocumentIdFilter.h>
#include <imtdb/ISqlDatabaseObjectDelegate.h>
#include <imtdb/imtdb.h>


/**
	\namespace imtauthdb
	\brief Authentication Database Persistence Layer Module

	The \b imtauthdb module provides SQL database persistence for the authentication
	and authorization system, storing users, roles, groups, permissions, sessions,
	and user settings in PostgreSQL or SQLite databases.
*/

namespace imtauthdb
{


/**
	Filter parameter (imtcol::IDocumentIdFilter) selecting users or groups holding any of the given roles.
*/
static const QByteArray s_roleFilterId = QByteArrayLiteral("RoleFilter");

/**
	Filter parameter (imtcol::IDocumentIdFilter) selecting roles or groups whose parents include any of the given ids.
*/
static const QByteArray s_parentFilterId = QByteArrayLiteral("ParentFilter");


inline QString JoinQuotedIds(const QByteArrayList& ids)
{
	QStringList quotedIds;
	for (const QByteArray& id : ids){
		quotedIds << QStringLiteral("'%1'").arg(imtdb::SqlEncode(QString::fromUtf8(id)));
	}

	return quotedIds.join(',');
}


/**
	SQL condition: the JSON array \c arrayKey of the document contains any of the ids.
*/
inline QString CreateArrayContainsAnyQuery(bool isSqlite, const QString& arrayKey, const QByteArrayList& ids)
{
	if (isSqlite){
		return QStringLiteral(R"(EXISTS (SELECT 1 FROM json_each(json_extract(root."Document", '$.%1')) AS item WHERE item.value IN (%2)))")
					.arg(arrayKey, JoinQuotedIds(ids));
	}

	return QStringLiteral(R"((root."Document"->'%1' ?| array[%2]))").arg(arrayKey, JoinQuotedIds(ids));
}


/**
	SQL condition: the per-product role lists of a user or a group contain any of the role ids.
*/
inline QString CreateProductRolesContainAnyQuery(bool isSqlite, const QByteArrayList& roleIds)
{
	if (isSqlite){
		return QStringLiteral(R"(EXISTS (SELECT 1 FROM json_each(json_extract(root."Document", '$.Products')) AS product, json_each(json_extract(product.value, '$.Roles')) AS role WHERE role.value IN (%1)))")
					.arg(JoinQuotedIds(roleIds));
	}

	return QStringLiteral(R"(EXISTS (SELECT 1 FROM jsonb_array_elements(coalesce(root."Document"->'Products', '[]'::jsonb)) AS product WHERE product->'Roles' ?| array[%1]))")
				.arg(JoinQuotedIds(roleIds));
}


/**
	Ids of the given document id filter parameter, empty if it is not set.
*/
inline QByteArrayList GetFilterIds(const iprm::IParamsSet& filterParams, const QByteArray& filterId)
{
	iprm::TParamsPtr<imtcol::IDocumentIdFilter> filterPtr(&filterParams, filterId, false);

	return filterPtr.IsValid() ? filterPtr->GetDocumentIds() : QByteArrayList();
}


/**
	Add a document id filter parameter with the given ids.
*/
inline void SetFilterIds(iprm::CParamsSet& filterParams, const QByteArray& filterId, const QByteArrayList& ids)
{
	istd::TUniqueInterfacePtr<imtcol::CDocumentIdFilter> filterPtr = new imtcol::CDocumentIdFilter();
	filterPtr->SetDocumentIds(ids);
	filterParams.SetEditableParameter(filterId, filterPtr.PopPtr(), true);
}


/**
	A reference dropped from a document, described the way the change generators of the document describe it.
*/
struct RemovedReference
{
	QByteArray operationTypeId;
	QByteArray key;
	QString keyName;
	QByteArray id;
};

typedef QList<RemovedReference> RemovedReferences;


/**
	Add to \c operationContext the owner and the tenant of \c sourceContextPtr and one reference change, so that
	an object updated because another object references it records that reference, not the operation of the source.
*/
inline void AddReferenceOperation(
			imtbase::COperationContext& operationContext,
			const imtbase::IOperationContext* sourceContextPtr,
			const QByteArray& operationTypeId,
			const QByteArray& key,
			const QString& keyName,
			const QByteArray& oldValue,
			const QByteArray& newValue)
{
	if (sourceContextPtr != nullptr){
		operationContext.SetOperationOwnerId(sourceContextPtr->GetOperationOwnerId());
		operationContext.SetTenantId(sourceContextPtr->GetTenantId());
	}

	imtbase::COperationDescription operationDescription;
	operationDescription.SetOperationTypeId(operationTypeId);
	operationDescription.SetKey(key);
	operationDescription.SetKeyName(keyName);
	operationDescription.SetOldValue(oldValue);
	operationDescription.SetNewValue(newValue);
	operationContext.GetChangesCollection()->InsertNewObject(QByteArrayLiteral("OperationInfo"), QString(), QString(), &operationDescription);
}


/**
	Create the queries storing the active objects selected by \c filterParams after \c removeFunction dropped
	their references to removed objects. \c removeFunction returns the dropped references; they become the
	revision description of the stored object, which is attributed to the owner of the removal.
	The objects in \c skippedIds are removed themselves and left as they are.
*/
template<class ObjectInterface, class RemoveFunction>
QByteArray CreateReferenceRemovalQuery(
			const imtbase::IObjectCollection& collection,
			const imtdb::ISqlDatabaseObjectDelegate& objectDelegate,
			const iprm::IParamsSet& filterParams,
			const imtbase::ICollectionInfo::Ids& skippedIds,
			RemoveFunction removeFunction,
			const imtbase::IOperationContext* operationContextPtr)
{
	QByteArray retVal;

	istd::TUniqueInterfacePtr<imtbase::IObjectCollectionIterator> iteratorPtr =
				collection.CreateObjectCollectionIterator(QByteArray(), 0, -1, &filterParams);
	if (!iteratorPtr.IsValid()){
		return retVal;
	}

	while (iteratorPtr->Next()){
		const QByteArray objectId = iteratorPtr->GetObjectId();
		if (skippedIds.contains(objectId)){
			continue;
		}

		imtbase::IObjectCollection::DataPtr dataPtr;
		if (!iteratorPtr->GetObjectData(dataPtr)){
			continue;
		}

		ObjectInterface* objectPtr = dataPtr.GetPtr<ObjectInterface>();
		if (objectPtr == nullptr){
			continue;
		}

		const RemovedReferences removedReferences = removeFunction(*objectPtr);
		if (removedReferences.isEmpty()){
			continue;
		}

		imtbase::COperationContext operationContext;
		for (const RemovedReference& removedReference : removedReferences){
			AddReferenceOperation(
						operationContext,
						operationContextPtr,
						removedReference.operationTypeId,
						removedReference.key,
						removedReference.keyName,
						removedReference.id,
						QByteArray());
		}

		retVal += objectDelegate.CreateUpdateObjectQuery(collection, objectId, *dataPtr, &operationContext, false);
	}

	return retVal;
}



/**
	The name of a user as the lists of users show it, read from its current row: the name of an active user, the ID of
	a user without a name or of a removed one. The alias names the row of the table of the users; without one the columns
	are named alone, as in the index on the table.
*/
inline QString UserName(const QString& alias, bool isPostgres)
{
	const QString prefix = alias.isEmpty() ? QString() : alias + QStringLiteral(".");
	const QString userId = imtdb::UuidAsText(prefix + QStringLiteral(R"("DocumentId")"), isPostgres);

	return QStringLiteral(R"(CASE WHEN %1"State" = 'Active' THEN COALESCE(NULLIF(%1"Name", ''), %2) ELSE %2 END)").arg(prefix, userId);
}


/**
	The key a list of users is sorted by. The table of the users keeps an index on it for its current rows, active or
	removed (CUserDatabaseDelegateComp): a list sorted so reads its portion along the index instead of sorting every row.
*/
inline QString UserNameKey(const QString& alias, bool isPostgres)
{
	return imtdb::TextSortKey(UserName(alias, isPostgres), isPostgres);
}


/**
	The state of a contract at a time, from the columns of the table of the contracts: the stored state is the one of
	its last change, the schedule saved with it tells what its dates made of it since. A row without a schedule keeps
	its stored state.
	\param alias		The table with its dot, e.g. "contract.", or empty.
	\param timeLiteral	The time as imtdb::SqlTimeLiteral() gives it.
*/
inline QString ContractStateAt(const QString& alias, const QString& timeLiteral)
{
	const QString signedState = QString::number(int(imtauth::CS_SIGNED));
	const QString activeState = QString::number(int(imtauth::CS_ACTIVE));

	return QStringLiteral(
				R"((CASE WHEN %1"State" NOT IN (%2, %3) THEN %1"State" )"
				R"(WHEN %1"EndsAt" IS NOT NULL AND %1"EndsAt" <= %4 THEN %1"EndState" )"
				R"(WHEN %1"StartsAt" IS NULL THEN %1"State" WHEN %1"StartsAt" > %4 THEN %2 ELSE %3 END))")
				.arg(alias, signedState, activeState, timeLiteral);
}


/**
	The states of the list, for an IN condition.
*/
inline QString ContractStateList(std::initializer_list<imtauth::ContractState> states)
{
	QStringList values;
	for (imtauth::ContractState state : states){
		values.append(QString::number(int(state)));
	}

	return values.join(QStringLiteral(", "));
}


} // namespace imtauthdb
