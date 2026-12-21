// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdb/CSqlDatabaseObjectCollectionComp.h>


// Qt includes
#include <QtSql/QSqlQuery>
#include <QtCore/QSharedPointer>

// ACF includes
#include <istd/CChangeNotifier.h>
#include <istd/CChangeGroup.h>
#include <idoc/CStandardDocumentMetaInfo.h>
#include <ilog/CMessage.h>
#include <iprm/CParamsSet.h>
#include <iprm/TParamsPtr.h>

// ImtCore includes
#include <imtbase/CComplexCollectionFilter.h>
#include <imtbase/COperationChanges.h>
#include <imtbase/IRevisionController.h>
#include <imtbase/CParamsSetJoiner.h>
#include <imtdb/CDocumentActionJournalQueries.h>
#include <imtcol/IDocumentCollectionFilter.h>
#include <imtdb/CSqlDatabaseObjectCollectionIterator.h>
#include <imtdb/DocumentTableIndexes.h>
#include <imtdb/imtdb.h>


namespace imtdb
{


// public methods

CSqlDatabaseObjectCollectionComp::CSqlDatabaseObjectCollectionComp()
	:m_databaseAccessObserver(*this),
	m_isInitialized(false)
{
}


// reimplemented (ISqlDatabaseObjectCollection)

QByteArray CSqlDatabaseObjectCollectionComp::GetDatabaseId() const
{
	return QByteArrayLiteral("");
}


bool CSqlDatabaseObjectCollectionComp::AreInternalTransactionsEnabled() const
{
	QMutexLocker locker(&m_transactionDisableCountersMutex);

	Qt::HANDLE threadId = QThread::currentThreadId();

	return !m_transactionDisableCounters.contains(threadId);
}


bool CSqlDatabaseObjectCollectionComp::SetInternalTransactionsEnabled(bool isEnabled)
{
	QMutexLocker locker(&m_transactionDisableCountersMutex);

	Qt::HANDLE threadId = QThread::currentThreadId();

	if (m_transactionDisableCounters.contains(threadId)){
		Q_ASSERT(m_transactionDisableCounters[threadId] > 0);

		if (!isEnabled){
			m_transactionDisableCounters[threadId]++;
		}
		else{
			if (--m_transactionDisableCounters[threadId] == 0){
				m_transactionDisableCounters.remove(threadId);
			}
		}
	}
	else{
		if (!isEnabled){
			m_transactionDisableCounters[threadId] = 1;
		}
		else{
			return false;
		}
	}

	return true;
}


// reimplemented (imtbase::IObjectCollection)

const imtbase::IRevisionController* CSqlDatabaseObjectCollectionComp::GetRevisionController() const
{
	if (m_objectDelegateCompPtr.IsValid()){
		return CompCastPtr<imtbase::IRevisionController>(m_objectDelegateCompPtr.GetPtr());
	}

	return nullptr;
}


const imtbase::ICollectionDataController* CSqlDatabaseObjectCollectionComp::GetDataController() const
{
	return m_collectionDataControllerCompPtr.GetPtr();
}


imtbase::IObjectCollection::OperationStatus CSqlDatabaseObjectCollectionComp::GetLastOperationStatus() const
{
	QMutexLocker locker(&m_operationStatusesMutex);

	return m_operationStatuses.value(QThread::currentThreadId(), OS_UNKNOWN);
}


int CSqlDatabaseObjectCollectionComp::GetOperationFlags(const QByteArray& /*objectId*/) const
{
	return OF_ALL;
}


QByteArray CSqlDatabaseObjectCollectionComp::InsertNewObject(
			const QByteArray& typeId,
			const QString& name,
			const QString& description,
			const istd::IChangeable* defaultValuePtr,
			const QByteArray& proposedObjectId,
			const idoc::IDocumentMetaInfo* dataMetaInfoPtr,
			const idoc::IDocumentMetaInfo* collectionItemMetaInfoPtr,
			const imtbase::IOperationContext* operationContextPtr)
{
	SetLastOperationStatus(OS_FAILED);

	if (!m_objectDelegateCompPtr.IsValid()){
		return nullptr;
	}

	QByteArray objectId = proposedObjectId;
	if (objectId.isEmpty()){
		objectId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	}

	if (!IsObjectTypeSupported(typeId)){
		SendErrorMessage(0, QStringLiteral(R"(Object type ID "%1" not supported)").arg(typeId));

		return QByteArray();
	}

	imtbase::COperationContext generatedContext;
	operationContextPtr = PrepareOperationContext(QByteArrayLiteral("Create"), objectId, defaultValuePtr, operationContextPtr, generatedContext);

	imtdb::IDatabaseObjectDelegate::NewObjectQuery objectQuery = m_objectDelegateCompPtr->CreateNewObjectQuery(
				typeId,
				objectId,
				name,
				description,
				defaultValuePtr,
				operationContextPtr);
	if (objectQuery.query.isEmpty()){
		SendErrorMessage(0, "Database query could not be created", "Database collection");

		return nullptr;
	}

	const QByteArray markerQuery = CreateUnrecordedWriteMarker(operationContextPtr, objectQuery.query);

	istd::IChangeable::ChangeSet changeSet(CF_ADDED);
	changeSet.SetChangeInfo(CN_ELEMENT_INSERTED, objectId);

	if (operationContextPtr != nullptr){
		AddOperationContextToChangeSet(*operationContextPtr, changeSet);
	}

	istd::CChangeNotifier changeNotifier(this, &changeSet);

	QVariantMap bindValues = objectQuery.bindValues;
	bool transactionSuccess = false;

	if(bindValues.isEmpty()){
		transactionSuccess = ExecuteTransaction(markerQuery + objectQuery.query);
	}
	else{
		transactionSuccess = ExecuteBoundTransaction(markerQuery, objectQuery.query, bindValues);
	}

	if (!transactionSuccess){
		changeNotifier.Abort();
	}
	else{
		if (dataMetaInfoPtr != nullptr){
			QByteArray metaQuery = m_objectDelegateCompPtr->CreateDataMetaInfoQuery(*this, objectId, dataMetaInfoPtr);
			if(!metaQuery.isEmpty()){
				if(bindValues.isEmpty()){
					ExecuteTransaction(metaQuery);
				}
				else{
					ExecuteTransaction(metaQuery, bindValues);
				}
			}
		}
		if (collectionItemMetaInfoPtr != nullptr){
			QByteArray collectionItemMetaQuery = m_objectDelegateCompPtr->CreateCollectionItemMetaInfoQuery(*this, objectId, collectionItemMetaInfoPtr);
			if(!collectionItemMetaQuery.isEmpty()){
				if(bindValues.isEmpty()){
					ExecuteTransaction(collectionItemMetaQuery);
				}
				else{
					ExecuteTransaction(collectionItemMetaQuery, bindValues);
				}
			}
		}

		SetLastOperationStatus(OS_OK);

		return objectId;
	}

	return QByteArray();
}


bool CSqlDatabaseObjectCollectionComp::RemoveElements(const Ids& elementIds, const imtbase::IOperationContext* operationContextPtr)
{
	SetLastOperationStatus(OS_FAILED);

	if (!m_objectDelegateCompPtr.IsValid()){
		return false;
	}

	QByteArray query = m_objectDelegateCompPtr->CreateDeleteObjectsQuery(*this, elementIds, operationContextPtr);
	query.prepend(CreateUnrecordedWriteMarker(operationContextPtr, query));
	if (query.isEmpty()){
		SendErrorMessage(0, "Database query could not be created", "Database collection");

		return false;
	}

	imtbase::ICollectionInfo::MultiElementNotifierInfo notifierInfo;
	notifierInfo.elementIds = elementIds;

	istd::IChangeable::ChangeSet changeSet(CF_REMOVED);
	changeSet.SetChangeInfo(CN_ELEMENTS_REMOVED, QVariant::fromValue(notifierInfo));

	if (operationContextPtr != nullptr){
		AddOperationContextToChangeSet(*operationContextPtr, changeSet);
	}

	istd::CChangeNotifier changeNotifier(this, &changeSet);

	if (ExecuteTransaction(query)){
		SetLastOperationStatus(OS_OK);

		return true;
	}

	changeNotifier.Abort();

	return false;
}


bool CSqlDatabaseObjectCollectionComp::RemoveElementSet(
			const iprm::IParamsSet* selectionParamsPtr,
			const imtbase::IOperationContext* operationContextPtr)
{
	SetLastOperationStatus(OS_FAILED);

	if (!m_objectDelegateCompPtr.IsValid()){
		return false;
	}

	QByteArray query = m_objectDelegateCompPtr->CreateDeleteObjectSetQuery(*this, selectionParamsPtr, operationContextPtr);
	query.prepend(CreateUnrecordedWriteMarker(operationContextPtr, query));
	if (query.isEmpty()){
		SendErrorMessage(0, "Database query could not be created", "Database collection");

		return false;
	}

	imtbase::ICollectionInfo::MultiElementNotifierInfo notifierInfo;
	notifierInfo.elementIds = GetElementIds(0, -1, selectionParamsPtr);

	istd::IChangeable::ChangeSet changeSet(CF_REMOVED);
	changeSet.SetChangeInfo(CN_ELEMENTS_REMOVED, QVariant::fromValue(notifierInfo));

	if (operationContextPtr != nullptr){
		AddOperationContextToChangeSet(*operationContextPtr, changeSet);
	}

	istd::CChangeNotifier changeNotifier(this, &changeSet);

	if (ExecuteTransaction(query)){
		SetLastOperationStatus(OS_OK);

		return true;
	}

	changeNotifier.Abort();

	return false;
}


bool CSqlDatabaseObjectCollectionComp::RestoreObjects(
			const Ids& objectIds,
			const imtbase::IOperationContext* operationContextPtr)
{
	SetLastOperationStatus(OS_FAILED);

	if (!m_objectDelegateCompPtr.IsValid()){
		return false;
	}

	QByteArray query = m_objectDelegateCompPtr->CreateRestoreObjectsQuery(*this, objectIds, operationContextPtr);
	query.prepend(CreateUnrecordedWriteMarker(operationContextPtr, query));
	if (query.isEmpty()){
		SendErrorMessage(0, "Database query could not be created", "Database collection");

		return false;
	}

	imtbase::ICollectionInfo::MultiElementNotifierInfo notifierInfo;
	notifierInfo.elementIds = objectIds;

	istd::IChangeable::ChangeSet changeSet(CF_RESTORED);
	changeSet.SetChangeInfo(CN_ELEMENTS_RESTORED, QVariant::fromValue(notifierInfo));

	if (operationContextPtr != nullptr){
		AddOperationContextToChangeSet(*operationContextPtr, changeSet);
	}

	istd::CChangeNotifier changeNotifier(this, &changeSet);

	if (ExecuteTransaction(query)){
		SetLastOperationStatus(OS_OK);

		return true;
	}

	changeNotifier.Abort();

	return false;
}


bool CSqlDatabaseObjectCollectionComp::RestoreObjectSet(
			const iprm::IParamsSet* selectionParamsPtr,
			const imtbase::IOperationContext* operationContextPtr)
{
	SetLastOperationStatus(OS_FAILED);

	if (!m_objectDelegateCompPtr.IsValid()){
		return false;
	}

	QByteArray query = m_objectDelegateCompPtr->CreateRestoreObjectSetQuery(*this, selectionParamsPtr, operationContextPtr);
	query.prepend(CreateUnrecordedWriteMarker(operationContextPtr, query));
	if (query.isEmpty()){
		SendErrorMessage(0, "Database query could not be created", "Database collection");

		return false;
	}

	imtbase::ICollectionInfo::MultiElementNotifierInfo notifierInfo;
	notifierInfo.elementIds = imtbase::ICollectionInfo::Ids();

	istd::IChangeable::ChangeSet changeSet(CF_RESTORED);
	changeSet.SetChangeInfo(CN_ALL_CHANGED, QVariant::fromValue(notifierInfo));

	if (operationContextPtr != nullptr){
		AddOperationContextToChangeSet(*operationContextPtr, changeSet);
	}

	istd::CChangeNotifier changeNotifier(this, &changeSet);

	if (ExecuteTransaction(query)){
		SetLastOperationStatus(OS_OK);

		return true;
	}

	changeNotifier.Abort();

	return false;
}


const istd::IChangeable* CSqlDatabaseObjectCollectionComp::GetObjectPtr(const QByteArray& /*objectId*/) const
{
	return nullptr;
}


bool CSqlDatabaseObjectCollectionComp::GetObjectData(const QByteArray& objectId, DataPtr& dataPtr, const iprm::IParamsSet* dataConfigurationPtr) const
{
	if (!m_objectDelegateCompPtr.IsValid()){
		return false;
	}

	if (!m_dbEngineCompPtr.IsValid()){
		SendCriticalMessage(0, "Invalid component configuration: Database engine missing", "Database collection");

		return false;
	}

	if (objectId.isEmpty()){
		return false;
	}

	QByteArray objectSelectionQuery = m_objectDelegateCompPtr->GetSelectionQuery(objectId, -1, -1, dataConfigurationPtr);
	if (objectSelectionQuery.isEmpty()){
		return false;
	}

	QSqlError sqlError;
	QSqlQuery sqlQuery = m_dbEngineCompPtr->ExecSqlQuery(objectSelectionQuery, &sqlError);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "Database collection");

		return false;
	}

	if (!sqlQuery.next()){
		return false;
	}

	istd::IChangeableUniquePtr objectPtr = m_objectDelegateCompPtr->CreateObjectFromRecord(sqlQuery.record(), dataConfigurationPtr);
	dataPtr.FromUnique(std::move(objectPtr));

	return dataPtr.IsValid();
}


bool CSqlDatabaseObjectCollectionComp::SetObjectData(
			const Id& objectId,
			const istd::IChangeable& object,
			CompatibilityMode /*mode*/,
			const imtbase::IOperationContext* operationContextPtr)
{
	SetLastOperationStatus(OS_FAILED);

	if (!m_objectDelegateCompPtr.IsValid()){
		return false;
	}

	// The changes generated here are compared with the stored document. If another client writes the document between
	// that read and this write, the write is refused as a conflict and the changes are generated again from the
	// revision that is then replaced. Inside an outer transaction the conflict aborts it, so it is not repeated there.
	constexpr int s_maxGeneratedWriteAttempts = 3;

	// A revision base that the caller gives is kept, also when the changes are generated here: the caller read it before
	// it prepared the object, so a write against another state must be refused and not repeated with a newer base.
	imtbase::IUpdateRevisionBase::RevisionState callerRevisionBase;
	const auto* callerRevisionBasePtr = dynamic_cast<const imtbase::IUpdateRevisionBase*>(operationContextPtr);
	if (callerRevisionBasePtr != nullptr){
		callerRevisionBase = callerRevisionBasePtr->GetUpdateRevisionBase();
	}
	const bool hasCallerRevisionBase = callerRevisionBase.IsValid();

	for (int attempt = 1; ; ++attempt){
		imtbase::COperationContext generatedContext;

		if (IsChangeGenerationNeeded(operationContextPtr)){
			imtbase::IUpdateRevisionBase::RevisionState revisionBase = callerRevisionBase;

			// Read before the changes are generated: the stored document they compare with is this revision or a newer one.
			if (!hasCallerRevisionBase && !m_objectDelegateCompPtr->GetRevisionState(objectId, revisionBase)){
				SendErrorMessage(
							0,
							QStringLiteral("The object '%1' was not written: its revisions could not be read").arg(QString::fromUtf8(objectId)),
							"Database collection");

				return false;
			}

			generatedContext.SetUpdateRevisionBase(revisionBase);
		}

		const imtbase::IOperationContext* writeContextPtr = PrepareOperationContext(QByteArrayLiteral("Update"), objectId, &object, operationContextPtr, generatedContext);

		auto objectQuery = m_objectDelegateCompPtr->CreateUpdateObjectQueryWithParameters(*this, objectId, object, writeContextPtr);
		if (objectQuery.query.isEmpty()){
			SendErrorMessage(0, "Database query could not be created", "Database collection");

			return false;
		}

		const QByteArray markerQuery = CreateUnrecordedWriteMarker(writeContextPtr, objectQuery.query);

		istd::IChangeable::ChangeSet changeSet(CF_OBJECT_DATA_CHANGED);
		changeSet.SetChangeInfo(CN_OBJECT_DATA_CHANGED, objectId);

		if (writeContextPtr != nullptr){
			AddOperationContextToChangeSet(*writeContextPtr, changeSet);
		}

		istd::CChangeNotifier changeNotifier(this, &changeSet);

		const bool transactionSuccess = objectQuery.bindValues.isEmpty()
											? ExecuteTransaction(markerQuery + objectQuery.query)
											: ExecuteBoundTransaction(markerQuery, objectQuery.query, objectQuery.bindValues);
		if (transactionSuccess){
			SetLastOperationStatus(OS_OK);

			return true;
		}

		changeNotifier.Abort();

		ReportRevisionConflict(objectId, writeContextPtr);

		const bool isRepeatable =
					(writeContextPtr == &generatedContext)
					&& !hasCallerRevisionBase
					&& generatedContext.GetUpdateRevisionBase().IsValid()
					&& (GetLastOperationStatus() == OS_CONFLICT)
					&& AreInternalTransactionsEnabled()
					&& (attempt < s_maxGeneratedWriteAttempts);
		if (!isRepeatable){
			return false;
		}

		SetLastOperationStatus(OS_FAILED);
	}
}


imtbase::IObjectCollectionUniquePtr CSqlDatabaseObjectCollectionComp::CreateSubCollection(
			int offset,
			int count,
			const iprm::IParamsSet* selectionParamsPtr) const
{
	if (!m_objectCollectionFactoryCompPtr.IsValid()){
		return nullptr;
	}

	if (!m_dbEngineCompPtr.IsValid()){
		SendCriticalMessage(0, "Invalid component configuration: Database engine missing", "Database collection");

		return 0;
	}

	imtbase::IObjectCollectionUniquePtr collectionPtr = m_objectCollectionFactoryCompPtr.CreateInstance();

	if (m_objectDelegateCompPtr.IsValid()){
		QByteArray objectSelectionQuery = m_objectDelegateCompPtr->GetSelectionQuery(QByteArray(), offset, count, selectionParamsPtr);
		if (objectSelectionQuery.isEmpty()){
			return nullptr;
		}

		QSqlError sqlError;
		QSqlQuery sqlQuery = m_dbEngineCompPtr->ExecSqlQuery(objectSelectionQuery, &sqlError, true);
		if (sqlError.type() != QSqlError::NoError){
			SendErrorMessage(0, sqlError.text(), "Database collection");

			return nullptr;
		}

		while (sqlQuery.next()){
			istd::IChangeableUniquePtr dataPtr = m_objectDelegateCompPtr->CreateObjectFromRecord(sqlQuery.record());

			QByteArray objectId = m_objectDelegateCompPtr->GetObjectIdFromRecord(sqlQuery.record());
			QByteArray typeId = m_objectDelegateCompPtr->GetObjectTypeId(objectId);
			if (collectionPtr.IsValid()){
				collectionPtr->InsertNewObject(typeId, "", "", dataPtr.GetPtr(), objectId);
			}
		}
	}

	return collectionPtr;
}


// reimplemented (imtbase::IRevisionStateProvider)

bool CSqlDatabaseObjectCollectionComp::GetRevisionState(const QByteArray& objectId, imtbase::IUpdateRevisionBase::RevisionState& state) const
{
	state = imtbase::IUpdateRevisionBase::RevisionState();

	if (!m_objectDelegateCompPtr.IsValid()){
		return false;
	}

	return m_objectDelegateCompPtr->GetRevisionState(objectId, state);
}


// reimplemented (IObjectCollectionInfo)

const iprm::IOptionsList* CSqlDatabaseObjectCollectionComp::GetObjectTypesInfo() const
{
	if (m_objectDelegateCompPtr.IsValid()){
		return m_objectDelegateCompPtr->GetObjectTypeInfos();
	}

	SendCriticalMessage(0, "Invalid component configuration: Object delegate missing", "Database collection");

	return nullptr;
}


imtbase::ICollectionInfo::Id CSqlDatabaseObjectCollectionComp::GetObjectTypeId(const QByteArray& objectId) const
{
	if (m_objectDelegateCompPtr.IsValid()){
		return m_objectDelegateCompPtr->GetObjectTypeId(objectId);
	}

	SendCriticalMessage(0, "Invalid component configuration: Object delegate missing", "Database collection");

	return QByteArray();
}


idoc::MetaInfoPtr CSqlDatabaseObjectCollectionComp::GetDataMetaInfo(const Id& objectId) const
{
	if (m_objectDelegateCompPtr.IsValid()){
		QSqlRecord record = GetObjectRecord(objectId);
		if (!record.isEmpty()){
			idoc::MetaInfoPtr objectMetaInfoPtr;
			idoc::MetaInfoPtr collectionMetaInfoPtr;

			m_objectDelegateCompPtr->CreateObjectInfoFromRecord(record, objectMetaInfoPtr, collectionMetaInfoPtr);

			return objectMetaInfoPtr;
		}
	}
	else{
		SendCriticalMessage(0, "Invalid component configuration: Object delegate missing", "Database collection");
	}

	return idoc::MetaInfoPtr();
}


// reimplemented (ICollectionInfo)

int CSqlDatabaseObjectCollectionComp::GetElementsCount(const iprm::IParamsSet* selectionParamPtr, ilog::IMessageConsumer* /*logPtr*/) const
{
	if (!m_objectDelegateCompPtr.IsValid()){
		SendCriticalMessage(0, "Invalid component configuration: Object delegate missing", "Database collection");

		return 0;
	}

	if (!m_dbEngineCompPtr.IsValid()){
		SendCriticalMessage(0, "Invalid component configuration: Database engine missing", "Database collection");

		return 0;
	}

	if (!IsSelectionMade(selectionParamPtr)){
		SendErrorMessage(0, "The collection makes no set operation of the selection", "Database collection");

		return 0;
	}

	QByteArray countQuery = m_objectDelegateCompPtr->GetCountQuery(selectionParamPtr);
	if (!countQuery.isEmpty()){
		QSqlError sqlError;
		QSqlQuery result = m_dbEngineCompPtr->ExecSqlQuery(countQuery, &sqlError);

		if (sqlError.type() == QSqlError::NoError){
			if (result.first()){
				return result.value(0).toInt();
			}
		}
		else{
			SendErrorMessage(0, sqlError.text(), "Database collection");
		}
	}
	else{
		SendErrorMessage(0, "Database query could not be created", "Database collection");
	}

	return 0;
}


imtbase::ICollectionInfo::Ids CSqlDatabaseObjectCollectionComp::GetElementIds(
			int offset,
			int count,
			const iprm::IParamsSet* selectionParamsPtr,
			ilog::IMessageConsumer* logPtr) const
{
	Ids retVal;

	if (m_objectDelegateCompPtr.IsValid() && m_dbEngineCompPtr.IsValid()){
		if (!IsSelectionMade(selectionParamsPtr)){
			if (logPtr != nullptr){
				logPtr->AddMessage(ilog::IMessageConsumer::MessagePtr(new ilog::CMessage(istd::IInformationProvider::IC_ERROR, 0, QStringLiteral("The collection makes no set operation of the selection."), "CSqlDatabaseObjectCollectionComp")));
			}

			return Ids();
		}

		QByteArray objectSelectionQuery = m_objectDelegateCompPtr->GetSelectionQuery(QByteArray(), offset, count, selectionParamsPtr);
		if (objectSelectionQuery.isEmpty()){
			// No rows asked for, or a delegate that lists nothing unfiltered, is an empty selection; a filter it cannot express is a failed read
			if (logPtr != nullptr && count != 0 && selectionParamsPtr != nullptr){
				logPtr->AddMessage(ilog::IMessageConsumer::MessagePtr(new ilog::CMessage(istd::IInformationProvider::IC_ERROR, 0, QStringLiteral("The selection query could not be created."), "CSqlDatabaseObjectCollectionComp")));
			}

			return Ids();
		}

		QSqlError sqlError;
		QSqlQuery sqlQuery = m_dbEngineCompPtr->ExecSqlQuery(objectSelectionQuery, &sqlError, true);

		// A failed query is not an empty selection; the caller that asks can tell them apart
		if (sqlError.type() != QSqlError::NoError){
			if (logPtr != nullptr){
				logPtr->AddMessage(ilog::IMessageConsumer::MessagePtr(new ilog::CMessage(istd::IInformationProvider::IC_ERROR, 0, sqlError.text(), "CSqlDatabaseObjectCollectionComp")));
			}

			return Ids();
		}

		while (sqlQuery.next()){
			QByteArray objectId = m_objectDelegateCompPtr->GetObjectIdFromRecord(sqlQuery.record());
			Q_ASSERT(!objectId.isEmpty());

			retVal.push_back(objectId);
		}
	}

	return retVal;
}


bool CSqlDatabaseObjectCollectionComp::GetSubsetInfo(
			imtbase::ICollectionInfo& /*subsetInfo*/,
			int /*offset*/,
			int /*count*/,
			const iprm::IParamsSet* /*selectionParamsPtr*/,
			ilog::IMessageConsumer* /*logPtr*/) const
{
	return false;
}


imtbase::IObjectCollectionIterator* CSqlDatabaseObjectCollectionComp::CreateObjectCollectionIterator(
			const QByteArray& objectId,
			int offset,
			int count,
			const iprm::IParamsSet* selectionParamsPtr) const
{
	if (!m_objectDelegateCompPtr.IsValid() || !m_dbEngineCompPtr.IsValid() || !IsSelectionMade(selectionParamsPtr)){
		return nullptr;
	}

	QByteArray baseSelectionQuery = m_objectDelegateCompPtr->GetSelectionQuery(objectId, 0, -1, selectionParamsPtr);
	if (baseSelectionQuery.isEmpty()){
		return nullptr;
	}

	const auto execQuery = [this](const QString& query, QSqlQuery& result) -> bool{
		QSqlError sqlError;
		result = m_dbEngineCompPtr->ExecSqlQuery(query.toUtf8(), &sqlError, true);
		if (sqlError.type() != QSqlError::NoError){
			SendErrorMessage(0, sqlError.text(), "Database collection");
			qDebug() << "SQL-error" << RedactSqlForLog(query);

			return false;
		}

		return true;
	};

	const QString selectionQuery = QString::fromUtf8(baseSelectionQuery);

	/**
		The total is counted by a separate query that wraps the exact selection:
		- Not COUNT(*) OVER(): a window function can't emit its first row until it has read the whole
		  selection, so every page would cost as much as reading the entire table. Without it,
		  OFFSET/LIMIT can stop after the page.
		- Not GetCountQuery(): it is built apart from GetSelectionQuery, so it can diverge from it
		  (DISTINCT/GROUP BY, joins that filter or multiply rows, object id etc.),
		  and the total would then disagree with the pages. Wrapping the selection guarantees they match.
		- Not sorted: the order does not change the count, but neither PostgreSQL nor DuckDB drops the ORDER BY of a
		  subquery, so every row of the selection would be sorted to be counted. The selection is made with a copy of
		  the complex filter that sorts by nothing, over the parameters as they are.
		The count runs before the page query: the driver drops pending results when a second query runs.
		-1 makes the iterator use the number of rows it read: exact for lookups by id and unpaged reads.
	*/
	int totalCount = -1;
	if (objectId.isEmpty() && (count > 0 || offset > 0)){
		imtbase::CComplexCollectionFilter unsortedFilter;
		iprm::CParamsSet unsortedParams;
		unsortedParams.SetSlaveSet(selectionParamsPtr);

		iprm::TParamsPtr<imtbase::IComplexCollectionFilter> complexFilterPtr(selectionParamsPtr, QByteArrayLiteral("ComplexFilter"), false);
		if (complexFilterPtr.IsValid() && unsortedFilter.CopyFrom(*complexFilterPtr)){
			imtbase::IComplexCollectionFilter::Fields fields = unsortedFilter.GetFields();
			for (imtbase::IComplexCollectionFilter::FieldInfo& field : fields){
				field.metaInfo.flags &= ~imtbase::IComplexCollectionFilter::SO_SORT;
			}

			unsortedFilter.SetFields(fields);
			unsortedParams.SetEditableParameter(QByteArrayLiteral("ComplexFilter"), &unsortedFilter);
		}

		QSqlQuery countResult;
		const QString countQuery = QStringLiteral("SELECT COUNT(*) FROM (%1) AS _counted")
					.arg(m_objectDelegateCompPtr->GetSelectionQuery(objectId, 0, -1, &unsortedParams));
		if (!execQuery(countQuery, countResult) || !countResult.next()){
			return nullptr;
		}

		totalCount = countResult.value(0).toInt();
	}

	QString pageQuery = QStringLiteral("SELECT * FROM (%1) AS _base").arg(selectionQuery);

	const QByteArray driverId = m_dbEngineCompPtr->GetDatabaseDriverId();
	const bool isSQLite = (driverId == "QSQLITE");
	const bool isDuckDb = driverId.compare(QByteArrayLiteral("DUCKDB"), Qt::CaseInsensitive) == 0;
	const bool usesLimitOffset = isSQLite || isDuckDb;

	if (count > 0){
		if (usesLimitOffset){
			pageQuery += QStringLiteral(" LIMIT %1 OFFSET %2")
							.arg(QString::number(count), QString::number(qMax(0, offset)));
		}
		else{
			pageQuery += QStringLiteral(" OFFSET %1 ROWS FETCH NEXT %2 ROWS ONLY")
							.arg(QString::number(qMax(0, offset)), QString::number(count));
		}
	}
	else if (offset > 0 && usesLimitOffset){
		pageQuery += QStringLiteral(" LIMIT -1 OFFSET %1")
						.arg(offset);
	}

	QSqlQuery sqlQuery;
	if (!execQuery(pageQuery, sqlQuery)){
		return nullptr;
	}

	return new CSqlDatabaseObjectCollectionIterator(
		sqlQuery,
		m_objectDelegateCompPtr.GetPtr(),
		totalCount);
}


QVariant CSqlDatabaseObjectCollectionComp::GetElementInfo(const QByteArray& elementId, int infoType, ilog::IMessageConsumer* /*logPtr*/) const
{
	if (m_objectDelegateCompPtr.IsValid()){
		QSqlRecord record = GetObjectRecord(elementId);
		if (!record.isEmpty()){
			idoc::MetaInfoPtr objectMetaInfoPtr;
			idoc::MetaInfoPtr collectionMetaInfoPtr;

			if (bool isOk = m_objectDelegateCompPtr->CreateObjectInfoFromRecord(record, objectMetaInfoPtr, collectionMetaInfoPtr))
			{
				// #10856
				int metaInfoType = 0;
				QString result;

				switch (infoType){
				case EIT_NAME:
					metaInfoType = idoc::IDocumentMetaInfo::MIT_TITLE;
					break;
				case EIT_DESCRIPTION:
					metaInfoType = idoc::IDocumentMetaInfo::MIT_DESCRIPTION;
					break;
				default:
					return {};
				}

				if (collectionMetaInfoPtr.IsValid()){
					result = collectionMetaInfoPtr->GetMetaInfo(metaInfoType).toString();
				}
				if (result.isEmpty() && objectMetaInfoPtr.IsValid()){
					result = objectMetaInfoPtr->GetMetaInfo(metaInfoType).toString();
				}

				return result;
			}
		}
	}
	else{
		SendCriticalMessage(0, "Invalid component configuration: Object delegate missing", "Database collection");
	}

	return QVariant();
}


idoc::MetaInfoPtr CSqlDatabaseObjectCollectionComp::GetElementMetaInfo(const Id& elementId, ilog::IMessageConsumer* /*logPtr*/) const
{
	if (m_objectDelegateCompPtr.IsValid()){
		QSqlRecord record = GetObjectRecord(elementId);
		if (!record.isEmpty()){
			idoc::MetaInfoPtr objectMetaInfoPtr;
			idoc::MetaInfoPtr collectionMetaInfoPtr;

			m_objectDelegateCompPtr->CreateObjectInfoFromRecord(record, objectMetaInfoPtr, collectionMetaInfoPtr);

			return collectionMetaInfoPtr;
		}
	}
	else{
		SendCriticalMessage(0, "Invalid component configuration: Object delegate missing", "Database collection");
	}

	return idoc::MetaInfoPtr();
}


bool CSqlDatabaseObjectCollectionComp::SetElementName(const Id& elementId, const QString& name, ilog::IMessageConsumer* /*logPtr*/)
{
	if (!m_objectDelegateCompPtr.IsValid()){
		SendCriticalMessage(0, "Invalid component configuration: Object delegate missing", "Database collection");

		return false;
	}

	if (elementId.isEmpty()){
		return false;
	}

	// The delegate escapes the name
	QByteArray query = m_objectDelegateCompPtr->CreateRenameObjectQuery(*this, elementId, name, nullptr);
	if (query.isEmpty()){
		SendErrorMessage(0, "Database query could not be created", "Database collection");

		return false;
	}

	QByteArray objectSelectionQuery = m_objectDelegateCompPtr->GetSelectionQuery(elementId, -1, -1, nullptr);
	if (objectSelectionQuery.isEmpty()){
		return false;
	}

	istd::IChangeable::ChangeSet changeSet(CF_ELEMENT_RENAMED);
	changeSet.SetChangeInfo(CN_ELEMENT_RENAMED, elementId);

	istd::CChangeNotifier changeNotifier(this, &changeSet);

	if (!ExecuteTransaction(query)){
		changeNotifier.Abort();

		return false;
	}

	return true;
}


bool CSqlDatabaseObjectCollectionComp::SetElementDescription(const Id& elementId, const QString& description, ilog::IMessageConsumer* /*logPtr*/)
{
	if (!m_objectDelegateCompPtr.IsValid()){
		SendCriticalMessage(0, "Invalid component configuration: Object delegate missing", "Database collection");

		return false;
	}
	// The delegate escapes the description
	const QString limitedDescription = description.left(qMax(0, *m_maxLengthCommentAttrPtr));

	QByteArray query = m_objectDelegateCompPtr->CreateDescriptionObjectQuery(*this, elementId, limitedDescription, nullptr);
	if (query.isEmpty()){
		SendErrorMessage(0, "Database query could not be created", "Database collection");

		return false;
	}

	istd::IChangeable::ChangeSet changeSet(CF_ELEMENT_DESCRIPTION_CHANGED);
	changeSet.SetChangeInfo(CN_ELEMENT_DESCRIPTION_CHANGED, elementId);

	istd::CChangeNotifier changeNotifier(this, &changeSet);

	if (!ExecuteTransaction(query)){
		changeNotifier.Abort();

		return false;
	}

	return true;
}


bool CSqlDatabaseObjectCollectionComp::SetElementEnabled(const Id& /*objectId*/, bool /*isEnabled*/, ilog::IMessageConsumer* /*logPtr*/)
{
	return false;
}


// reimplemented (istd::IChangeable)

bool CSqlDatabaseObjectCollectionComp::ResetData(CompatibilityMode /*mode*/)
{
	if (!m_objectDelegateCompPtr.IsValid()){
		SendCriticalMessage(0, "Invalid component configuration: Object delegate missing", "Database collection");

		return false;
	}

	QByteArray resetQuery = m_objectDelegateCompPtr->CreateResetQuery(*this);
	if (resetQuery.isEmpty()){
		SendErrorMessage(0, "Database query could not be created", "Database collection");

		return false;
	}
	if (ExecuteTransaction(resetQuery)){
		istd::CChangeNotifier changeNotifier(this);

		return true;
	}

	return false;
}


// protected methods

bool CSqlDatabaseObjectCollectionComp::IsObjectTypeSupported(const QByteArray& typeId) const
{
	//! \todo REMOVE IT and replace by checking if the typeId is empty!
	//! Adapt all controllers working with a single document type to use the empty type-ID.
	if (typeId == "DocumentInfo"){
		return true;
	}

	if (m_objectDelegateCompPtr.IsValid()){
		const iprm::IOptionsList* infosPtr = m_objectDelegateCompPtr->GetObjectTypeInfos();
		if (infosPtr == nullptr){
			return true;
		}

		int count = infosPtr->GetOptionsCount();
		for (int i = 0; i < count; i++){
			if (infosPtr->GetOptionId(i) == typeId){
				return true;
			}
		}

		return false;
	}

	return false;
}


bool CSqlDatabaseObjectCollectionComp::ExecuteTransaction(const QByteArray& sqlQuery) const
{
	if (!m_dbEngineCompPtr.IsValid()){
		SendCriticalMessage(0, "Invalid component configuration: Database engine missing", "Database collection");

		return false;
	}

	QStringList queryList = imtdb::SplitSqlStatements(QString::fromUtf8(sqlQuery));

	if (AreInternalTransactionsEnabled()){
		if (!m_dbEngineCompPtr->BeginTransaction()){
			qCritical() << "Failed to begin SQL transaction with queries:" << sqlQuery;

			return false;
		}
	}

	for (QString& singleQuery: queryList){
		if (!singleQuery.isEmpty()){
			QSqlError error;
			singleQuery = singleQuery.replace('\b', ';');
			m_dbEngineCompPtr->ExecSqlQuery(singleQuery.toUtf8(), &error);
			if (error.type() != QSqlError::NoError){
				ReportExecutionError(error, singleQuery.toUtf8());

				qDebug() << "SQL-error: " << singleQuery;

				if (AreInternalTransactionsEnabled()){
					m_dbEngineCompPtr->CancelTransaction();
				}

				return false;
			}
		}
	}

	if (AreInternalTransactionsEnabled()){
		if (!m_dbEngineCompPtr->FinishTransaction()){
			qCritical() << "Failed to finish SQL transaction with queries:" << sqlQuery;

			return false;
		}
	}

	return true;
}


bool CSqlDatabaseObjectCollectionComp::ExecuteTransaction(const QByteArray& sqlQuery, const QVariantMap& bindValues) const
{
	if (!m_dbEngineCompPtr.IsValid()){
		SendCriticalMessage(0, "Invalid component configuration: Database engine missing", "Database collection");

		return false;
	}

	if (AreInternalTransactionsEnabled()){
		if (!m_dbEngineCompPtr->BeginTransaction()){
			qCritical() << "Failed to begin SQL transaction with queries:" << sqlQuery;

			return false;
		}
	}

	QSqlError error;
	m_dbEngineCompPtr->ExecSqlQuery(sqlQuery, bindValues, &error);

	if (error.type() != QSqlError::NoError){
		ReportExecutionError(error, sqlQuery);
		qDebug() << "SQL-error: " << sqlQuery;

		if (AreInternalTransactionsEnabled()){
			m_dbEngineCompPtr->CancelTransaction();
		}

		return false;
	}

	if (AreInternalTransactionsEnabled()){
		if (!m_dbEngineCompPtr->FinishTransaction()){
			qCritical() << "Failed to finish SQL transaction with queries:" << sqlQuery;

			return false;
		}
	}

	return true;
}


void CSqlDatabaseObjectCollectionComp::SetLastOperationStatus(OperationStatus status) const
{
	QMutexLocker locker(&m_operationStatusesMutex);

	m_operationStatuses[QThread::currentThreadId()] = status;
}


void CSqlDatabaseObjectCollectionComp::ReportExecutionError(const QSqlError& error, const QByteArray& sqlQuery) const
{
	QString tableName = DocumentTableIndexes::GetWriteConflictTable(error, QString::fromUtf8(sqlQuery));
	if (tableName.isEmpty() && m_objectDelegateCompPtr.IsValid()){
		const QString delegateTableName = QString::fromUtf8(m_objectDelegateCompPtr->GetTableName());
		if (!delegateTableName.isEmpty() && DocumentTableIndexes::IsWriteConflict(error, delegateTableName)){
			tableName = delegateTableName;
		}
	}
	if (!tableName.isEmpty()){
		SetLastOperationStatus(OS_CONFLICT);
		SendWarningMessage(0, QStringLiteral("A concurrent change of the same document in the table '%1' was refused: %2").arg(tableName, error.text()), "Database collection");

		return;
	}

	SendErrorMessage(0, error.text(), "Database collection");
}


QSqlRecord CSqlDatabaseObjectCollectionComp::GetObjectRecord(const QByteArray& objectId) const
{
	if (!m_objectDelegateCompPtr.IsValid()){
		SendCriticalMessage(0, "Invalid component configuration: Object delegate missing", "Database collection");

		return QSqlRecord();
	}

	if (!m_dbEngineCompPtr.IsValid()){
		SendCriticalMessage(0, "Invalid component configuration: Database engine missing", "Database collection");

		return QSqlRecord();
	}

	if (objectId.isEmpty()){
		return QSqlRecord();
	}

	QByteArray objectSelectionQuery = m_objectDelegateCompPtr->GetSelectionQuery(objectId);
	if (!objectSelectionQuery.isEmpty()){
		QSqlError sqlError;
		QSqlQuery sqlQuery = m_dbEngineCompPtr->ExecSqlQuery(objectSelectionQuery, &sqlError, true);
		if (sqlError.type() != QSqlError::NoError){
			SendErrorMessage(0, sqlError.text(), "Database collection");
		}

		if (sqlQuery.next()){
			return sqlQuery.record();
		}
	}

	return QSqlRecord();
}


void CSqlDatabaseObjectCollectionComp::OnDatabaseAccessChanged(
			const istd::IChangeable::ChangeSet& /*changeSet*/,
			const imtdb::IDatabaseLoginSettings* /*databaseAccessSettingsPtr*/)
{
	istd::CChangeNotifier changeNotifier(this);
}


// reimplemented (icomp::CComponentBase)

void CSqlDatabaseObjectCollectionComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	m_dbEngineCompPtr.EnsureInitialized();
	m_objectDelegateCompPtr.EnsureInitialized();

	m_isInitialized = false;

	if (m_databaseAccessSettingsCompPtr.IsValid()){
		m_databaseAccessObserver.RegisterObject(m_databaseAccessSettingsCompPtr.GetPtr(), &CSqlDatabaseObjectCollectionComp::OnDatabaseAccessChanged);
	}

	m_isInitialized = true;
}


void CSqlDatabaseObjectCollectionComp::OnComponentDestroyed()
{
	m_databaseAccessObserver.UnregisterAllObjects();

	BaseClass::OnComponentDestroyed();
}


// private methods

QByteArray CSqlDatabaseObjectCollectionComp::CreateUnrecordedWriteMarker(const imtbase::IOperationContext* operationContextPtr, const QByteArray& query) const
{
	if (query.isEmpty() || CDocumentActionJournalQueries::GetDocumentActionId(operationContextPtr).isEmpty() || !m_objectDelegateCompPtr.IsValid()){
		return QByteArray();
	}

	// A delegate that records the documents it writes adds the entries to its statements
	if (CDocumentActionJournalQueries::ContainsEntryQuery(query)){
		return QByteArray();
	}

	return CDocumentActionJournalQueries::CreateUnrecordedEntryQuery(
				operationContextPtr,
				m_objectDelegateCompPtr->GetTableScheme(),
				m_objectDelegateCompPtr->GetTableName()).toUtf8();
}


bool CSqlDatabaseObjectCollectionComp::ExecuteBoundTransaction(const QByteArray& leadingQuery, const QByteArray& sqlQuery, const QVariantMap& bindValues) const
{
	if (leadingQuery.isEmpty()){
		return ExecuteTransaction(sqlQuery, bindValues);
	}

	if (!m_dbEngineCompPtr.IsValid()){
		SendCriticalMessage(0, "Invalid component configuration: Database engine missing", "Database collection");

		return false;
	}

	// A statement with bound values is prepared alone: the leading statements are executed before it, in its transaction
	const bool isOwnTransaction = AreInternalTransactionsEnabled();
	if (isOwnTransaction && !m_dbEngineCompPtr->BeginTransaction()){
		qCritical() << "Failed to begin SQL transaction with queries:" << sqlQuery;

		return false;
	}

	QSqlError error;
	for (QString singleQuery: imtdb::SplitSqlStatements(QString::fromUtf8(leadingQuery))){
		if (singleQuery.trimmed().isEmpty()){
			continue;
		}

		singleQuery.replace('\b', ';');

		m_dbEngineCompPtr->ExecSqlQuery(singleQuery.toUtf8(), &error);
		if (error.type() != QSqlError::NoError){
			ReportExecutionError(error, singleQuery.toUtf8());
			break;
		}
	}

	if (error.type() == QSqlError::NoError){
		m_dbEngineCompPtr->ExecSqlQuery(sqlQuery, bindValues, &error);
		if (error.type() != QSqlError::NoError){
			ReportExecutionError(error, sqlQuery);
		}
	}

	if (error.type() != QSqlError::NoError){
		if (isOwnTransaction){
			m_dbEngineCompPtr->CancelTransaction();
		}

		return false;
	}

	if (isOwnTransaction && !m_dbEngineCompPtr->FinishTransaction()){
		qCritical() << "Failed to finish SQL transaction with queries:" << sqlQuery;

		return false;
	}

	return true;
}


void CSqlDatabaseObjectCollectionComp::AddOperationContextToChangeSet(const imtbase::IOperationContext& operationContext, istd::IChangeable::ChangeSet& changeSet) const
{
	imtbase::IOperationContext::OperationContextInfo info = operationContext.GetOperationOwnerId();
	changeSet.SetChangeInfo(
				imtbase::IOperationContext::OPERATION_CONTEXT_INFO,
				QVariant::fromValue<imtbase::IOperationContext::OperationContextInfo>(info));
}


void CSqlDatabaseObjectCollectionComp::ReportRevisionConflict(const QByteArray& objectId, const imtbase::IOperationContext* operationContextPtr) const
{
	if (GetLastOperationStatus() == OS_CONFLICT){
		return;
	}

	const auto* revisionBasePtr = dynamic_cast<const imtbase::IUpdateRevisionBase*>(operationContextPtr);
	if (revisionBasePtr == nullptr){
		return;
	}

	const imtbase::IUpdateRevisionBase::RevisionState expectedState = revisionBasePtr->GetUpdateRevisionBase();
	if (!expectedState.IsValid()){
		return;
	}

	// A refusal without a unique index of the table (the NOT NULL column DocumentId after a deletion, the legacy delegate,
	// a partial index of SQLite) comes with another error: the revisions tell whether the document changed in the meantime.
	imtbase::IUpdateRevisionBase::RevisionState currentState;
	if (!m_objectDelegateCompPtr->GetRevisionState(objectId, currentState)){
		return;
	}

	if (currentState != expectedState){
		SetLastOperationStatus(OS_CONFLICT);

		SendWarningMessage(
					0,
					QStringLiteral("A concurrent change of the object '%1' was refused: it was written against revision %2%3, the current revision is %4%5")
								.arg(QString::fromUtf8(objectId))
								.arg(expectedState.currentRevision)
								.arg(expectedState.isCurrentActive ? QString() : QStringLiteral(" (deleted)"))
								.arg(currentState.currentRevision)
								.arg(currentState.isCurrentActive ? QString() : QStringLiteral(" (deleted)")),
					"Database collection");
	}
}


bool CSqlDatabaseObjectCollectionComp::IsChangeGenerationNeeded(const imtbase::IOperationContext* operationContextPtr) const
{
	// Changes that the caller generated (a GraphQL controller, for example) are kept.
	return m_documentChangeGeneratorCompPtr.IsValid() && !imtbase::COperationChanges::HasChanges(operationContextPtr);
}


const imtbase::IOperationContext* CSqlDatabaseObjectCollectionComp::PrepareOperationContext(
			const QByteArray& operationTypeId,
			const QByteArray& objectId,
			const istd::IChangeable* objectPtr,
			const imtbase::IOperationContext* operationContextPtr,
			imtbase::COperationContext& generatedContext) const
{
	if (!IsChangeGenerationNeeded(operationContextPtr)){
		return operationContextPtr;
	}

	if (operationContextPtr != nullptr){
		generatedContext.SetOperationOwnerId(operationContextPtr->GetOperationOwnerId());
		generatedContext.SetTenantId(operationContextPtr->GetTenantId(), operationContextPtr->GetTenantType());
		generatedContext.SetOperationDescription(operationContextPtr->GetOperationDescription());

		// The write stays part of the caller's document action: without it, the write would not be journaled.
		const auto* documentActionContextPtr = dynamic_cast<const imtbase::IDocumentActionContext*>(operationContextPtr);
		if (documentActionContextPtr != nullptr){
			generatedContext.SetDocumentActionId(documentActionContextPtr->GetDocumentActionId());
			generatedContext.SetExpectedRevision(objectId, documentActionContextPtr->GetExpectedRevision(objectId));
		}
	}

	auto* changesPtr = dynamic_cast<imtbase::CObjectCollection*>(generatedContext.GetChangesCollection());
	if (changesPtr == nullptr){
		return operationContextPtr;
	}

	QString errorMessage;
	if (!m_documentChangeGeneratorCompPtr->GenerateDocumentChanges(operationTypeId, objectId, objectPtr, *changesPtr, errorMessage, nullptr)){
		SendWarningMessage(
					0,
					QStringLiteral("Changes of the object '%1' could not be generated: %2").arg(QString::fromUtf8(objectId), errorMessage),
					"Database collection");
	}

	// The generator marks changes it could not determine, so the context is used in any case.
	return &generatedContext;
}


bool CSqlDatabaseObjectCollectionComp::IsSelectionMade(const iprm::IParamsSet* selectionParamsPtr) const
{
	if (selectionParamsPtr == nullptr || selectionParamsPtr->GetParameter(imtcol::IDocumentCollectionFilter::SET_OPERATION_PARAM_ID) == nullptr){
		return true;
	}

	iprm::TParamsPtr<imtcol::IDocumentCollectionFilter> setOperationFilterPtr(
				selectionParamsPtr,
				imtcol::IDocumentCollectionFilter::SET_OPERATION_PARAM_ID,
				false);
	if (!setOperationFilterPtr.IsValid()){
		return false;
	}

	const imtcol::IDocumentCollectionFilter::DocumentStates operationStates = setOperationFilterPtr->GetDocumentStates();
	if (operationStates.count() != 1){
		return false;
	}

	// The query of the operation on all objects tells whether the delegate makes the operation.
	if (operationStates.first() == imtcol::IDocumentCollectionFilter::DS_ACTIVE){
		return !m_objectDelegateCompPtr->CreateDeleteObjectSetQuery(*this).isEmpty();
	}

	if (operationStates.first() == imtcol::IDocumentCollectionFilter::DS_DISABLED){
		return !m_objectDelegateCompPtr->CreateRestoreObjectSetQuery(*this).isEmpty();
	}
	return false;
}


} // namespace imtdb
