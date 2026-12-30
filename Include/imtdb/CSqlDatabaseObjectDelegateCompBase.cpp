// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdb/CSqlDatabaseObjectDelegateCompBase.h>


// Qt includes
#include <QtCore/QFile>
#include <QtCore/QRegularExpression>
#include <QtCore/QStringList>
#include <QtSql/QSqlRecord>
#include <QtSql/QSqlError>

// ACF includes
#include <istd/TOptDelPtr.h>
#include <iprm/CParamsSet.h>
#include <imod/TModelWrap.h>
#include <iprm/TParamsPtr.h>
#include <idoc/CStandardDocumentMetaInfo.h>

// ImtCore includes
#include <imtbase/imtbase.h>
#include <imtcol/IDocumentCollectionFilter.h>
#include <imtdb/CComplexCollectionFilterConverter.h>
#include <imtdb/CTagFilterSqlBuilder.h>
#include <imtdb/imtdb.h>


namespace imtdb
{


// public methods

QString CSqlDatabaseObjectDelegateCompBase::SqlEncode(const QString& sqlQuery) const
{
	return imtdb::SqlEncode(sqlQuery);
}

// reimplemented (imtdb::ISqlDatabaseObjectDelegate)

const iprm::IOptionsList* CSqlDatabaseObjectDelegateCompBase::GetObjectTypeInfos() const
{
	return m_typesCompPtr.GetPtr();
}


IDatabaseObjectDelegate::NewObjectQuery CSqlDatabaseObjectDelegateCompBase::CreateUpdateObjectQueryWithParameters(
			const imtbase::IObjectCollection& collection,
			const QByteArray& objectId,
			const istd::IChangeable& object,
			const imtbase::IOperationContext* operationContextPtr,
			bool useExternDelegate) const
{
	NewObjectQuery result;
	result.query = CreateUpdateObjectQuery(collection, objectId, object, operationContextPtr, useExternDelegate);
	return result;
}


QByteArray CSqlDatabaseObjectDelegateCompBase::GetObjectTypeId(const QByteArray& objectId) const
{
	if (objectId.isEmpty()){
		return QByteArray();
	}

	QByteArray objectSelectionQuery = GetSelectionQuery(objectId, -1, -1, nullptr);
	if (objectSelectionQuery.isEmpty()){
		return QByteArray();
	}

	QSqlError sqlError;
	QSqlQuery sqlQuery = m_databaseEngineCompPtr->ExecSqlQuery(objectSelectionQuery, &sqlError);
	if (sqlError.type() != QSqlError::NoError){
		return QByteArray();
	}

	if (!sqlQuery.last()){
		return QByteArray();
	}

	QString columnId = *m_objectTypeIdColumnAttrPtr;

	QSqlRecord record = sqlQuery.record();
	if (record.contains(columnId)){
		return imtdb::VariantToByteArray(record.value(columnId));
	}

	// Fallback:
	if (m_typesCompPtr.IsValid()){
		if (m_typesCompPtr->GetOptionsCount() == 1){
			return m_typesCompPtr->GetOptionId(0);
		}
	}

	return QByteArray();
}


QByteArray CSqlDatabaseObjectDelegateCompBase::GetCountQuery(const iprm::IParamsSet* paramsPtr) const
{
	QString filterQuery;
	if (paramsPtr != nullptr){
		if (!CreateFilterQuery(*paramsPtr, filterQuery)){
			return QByteArray();
		}
	}

	if (!m_tableSchemaAttrPtr.IsValid()){
		return QStringLiteral(R"(SELECT COUNT(*) FROM "%1" %2)").arg(*m_tableNameAttrPtr, filterQuery).toUtf8();
	}

	return QStringLiteral(R"(SELECT COUNT(*) FROM %0."%1" %2)")
					.arg(
						*m_tableSchemaAttrPtr,
						*m_tableNameAttrPtr,
						filterQuery
					).toUtf8();
}


QByteArray CSqlDatabaseObjectDelegateCompBase::GetSelectionQuery(
			const QByteArray& objectId,
			int offset,
			int count,
			const iprm::IParamsSet* paramsPtr) const
{
	if (!objectId.isEmpty()){
		if (m_tableSchemaAttrPtr.IsValid()){
			return QStringLiteral(R"(SELECT * FROM %1."%2" WHERE "%3" = '%4')")
						.arg(
							/*1*/ *m_tableSchemaAttrPtr,
							/*2*/ *m_tableNameAttrPtr,
							/*3*/ *m_objectIdColumnAttrPtr,
							/*4*/ SqlEncode(objectId)
						).toUtf8();
		}

		return QStringLiteral(R"(SELECT * FROM "%1" WHERE "%2" = '%3')")
						.arg(
							*m_tableNameAttrPtr,
							*m_objectIdColumnAttrPtr,
							SqlEncode(objectId)
						).toUtf8();
	}

	QString sortQuery;
	QString filterQuery;
	if (count == 0){
		return QByteArray();
	}

	istd::TOptDelPtr<const iprm::IParamsSet> selectionParamsPtr;
	if (paramsPtr != nullptr){
		selectionParamsPtr.SetPtr(paramsPtr, false);
	}
	else{
		selectionParamsPtr.SetPtr(new iprm::CParamsSet(), true);
	}

	if (selectionParamsPtr.IsValid()){
		if (!CreateFilterQuery(*selectionParamsPtr, filterQuery)){
			return QByteArray();
		}

		iprm::TParamsPtr<imtbase::IComplexCollectionFilter> complexFilterParamPtr(selectionParamsPtr.GetPtr(), QByteArrayLiteral("ComplexFilter"), false);
		if (complexFilterParamPtr.IsValid() && !CreateSortQuery(*complexFilterParamPtr, sortQuery)){
			return QByteArray();
		}
	}

	QByteArray paginationQuery;
	if (!CreatePaginationQuery(offset, count, paginationQuery)){
		return QByteArray();
	}

	const QString baseSelelectionQuery = selectionParamsPtr.IsValid()
				? CreateBaseSelectionQuery(*selectionParamsPtr)
				: GetBaseSelectionQuery();
	if (baseSelelectionQuery.isEmpty()){
		return QByteArray();
	}

	/**
		The page is cut from the sorted selection. The parts are given to one arg() call: chained calls would take a
		place marker in a part given before, such as '%1%' of a text filter, for their own.
	*/
	const QString retVal = QStringLiteral("%1 %2 %3 %4")
				.arg(
							/*1*/ baseSelelectionQuery,
							/*2*/ filterQuery,
							/*3*/ sortQuery,
							/*4*/ paginationQuery);

	return retVal.toUtf8();
}


QByteArray CSqlDatabaseObjectDelegateCompBase::GetObjectIdFromRecord(const QSqlRecord& record) const
{
	QString columnId = *m_objectIdColumnAttrPtr;

	if (record.contains(columnId)){
		return imtdb::VariantToByteArray(record.value(columnId));
	}

	return QByteArray();
}


QByteArray CSqlDatabaseObjectDelegateCompBase::GetObjectTypeIdFromRecord(const QSqlRecord& record) const
{
	QString columnId = *m_objectTypeIdColumnAttrPtr;

	if (record.contains(columnId)){
		return imtdb::VariantToByteArray(record.value(columnId));
	}

	return QByteArray();
}



bool CSqlDatabaseObjectDelegateCompBase::CreateObjectInfoFromRecord(
			const QSqlRecord& record,
			idoc::MetaInfoPtr& objectMetaInfoPtr,
			idoc::MetaInfoPtr& collectionItemMetaInfoPtr) const
{
	QByteArray typeId = GetObjectTypeIdFromRecord(record);
	objectMetaInfoPtr = CreateObjectMetaInfo(typeId);
	if (objectMetaInfoPtr.IsValid()){
		if (!SetObjectMetaInfoFromRecord(record, *objectMetaInfoPtr)){
			objectMetaInfoPtr.Reset();

			return false;
		}
	}

	collectionItemMetaInfoPtr.SetPtr(CreateCollectionItemMetaInfo(typeId));
	if (collectionItemMetaInfoPtr.IsValid()){
		if (!SetCollectionItemMetaInfoFromRecord(record, *collectionItemMetaInfoPtr)){
			collectionItemMetaInfoPtr.Reset();

			return false;
		}
	}

	return true;
}


QVariant CSqlDatabaseObjectDelegateCompBase::GetElementInfoFromRecord(const QSqlRecord& sqlRecord, const QByteArray& infoId) const
{
	if (sqlRecord.contains(infoId)){
		return sqlRecord.value(QString(infoId));
	}

	return QVariant();
}


QByteArray CSqlDatabaseObjectDelegateCompBase::CreateResetQuery(const imtbase::IObjectCollection& /*collection*/) const
{
	if (!m_tableSchemaAttrPtr.IsValid()){
		return QStringLiteral(R"(DELETE FROM "%1";)").arg(*m_tableNameAttrPtr).toUtf8();
	}

	return QStringLiteral(R"(DELETE FROM %0."%1";)")
			.arg(*m_tableSchemaAttrPtr, *m_tableNameAttrPtr).toUtf8();
}


QByteArray CSqlDatabaseObjectDelegateCompBase::CreateDataMetaInfoQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const QByteArray& /*objectId*/,
			const idoc::IDocumentMetaInfo* /*dataMetaInfoPtr*/) const
{
	QByteArray retVal;

	return retVal;
}


QByteArray CSqlDatabaseObjectDelegateCompBase::CreateCollectionItemMetaInfoQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const QByteArray& /*objectId*/,
			const idoc::IDocumentMetaInfo* /*collectionItemMetaInfoPtr*/) const
{
	QByteArray retVal;

	return retVal;
}


QByteArray CSqlDatabaseObjectDelegateCompBase::GetSelectionByMetaInfoQuery(
			const QByteArray& /*metaInfoId*/,
			const QVariant& /*metaInfoValue*/) const
{
	return QByteArray();
}


QByteArray CSqlDatabaseObjectDelegateCompBase::CreateUpdateMetaInfoQuery(const QSqlRecord& /*record*/) const
{
	return QByteArray();
}


QByteArray CSqlDatabaseObjectDelegateCompBase::GetTableName() const
{
	return *m_tableNameAttrPtr;
}


QByteArray CSqlDatabaseObjectDelegateCompBase::GetTableScheme() const
{
	if (m_tableSchemaAttrPtr.IsValid()){
		return *m_tableSchemaAttrPtr;
	}

	return QByteArray();
}


bool CSqlDatabaseObjectDelegateCompBase::GetRevisionState(const QByteArray& /*objectId*/, imtbase::IUpdateRevisionBase::RevisionState& state) const
{
	state = imtbase::IUpdateRevisionBase::RevisionState();

	return true;
}


QByteArray CSqlDatabaseObjectDelegateCompBase::CreateRestoreObjectsQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const imtbase::ICollectionInfo::Ids& /*objectIds*/,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	return QByteArray();
}


QByteArray CSqlDatabaseObjectDelegateCompBase::CreateRestoreObjectSetQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const iprm::IParamsSet* /*paramsPtr*/,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	return QByteArray();
}


QByteArray CSqlDatabaseObjectDelegateCompBase::CreateDeleteObjectsQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const imtbase::ICollectionInfo::Ids& objectIds,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	if (objectIds.isEmpty()){
		return QByteArray();
	}

	const QString retVal = QStringLiteral(R"(DELETE FROM %1 WHERE "%2" IN (%3);)")
				.arg(
							CreateTagTableReference(*m_tableNameAttrPtr),
							*m_objectIdColumnAttrPtr,
							imtdb::SqlValueList(objectIds));

	return retVal.toUtf8();
}


QByteArray CSqlDatabaseObjectDelegateCompBase::CreateDeleteObjectSetQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const iprm::IParamsSet* /*paramsPtr*/,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	return QByteArray();
}


QByteArray CSqlDatabaseObjectDelegateCompBase::CreateUpdateObjectQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const QByteArray& /*objectId*/,
			const istd::IChangeable& /*object*/,
			const imtbase::IOperationContext* /*operationContextPtr*/,
			bool /*useExternDelegate*/) const
{
	return QByteArray();
}


QByteArray CSqlDatabaseObjectDelegateCompBase::CreateRenameObjectQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const QByteArray& /*objectId*/,
			const QString& /*newObjectName*/,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	return QByteArray();
}


QByteArray CSqlDatabaseObjectDelegateCompBase::CreateDescriptionObjectQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const QByteArray& /*objectId*/,
			const QString& /*description*/,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	return QByteArray();
}


// protected methods

QString CSqlDatabaseObjectDelegateCompBase::GetBaseSelectionQuery() const
{
	if (!m_tableSchemaAttrPtr.IsValid()){
		return QStringLiteral(R"(SELECT * FROM "%1")").arg(*m_tableNameAttrPtr);
	}

	return QStringLiteral(R"(SELECT * FROM %0."%1")").arg(*m_tableSchemaAttrPtr, *m_tableNameAttrPtr);
}


idoc::IDocumentMetaInfo* CSqlDatabaseObjectDelegateCompBase::CreateCollectionItemMetaInfo(const QByteArray& /*typeId*/) const
{
	return new imod::TModelWrap<idoc::CStandardDocumentMetaInfo>;
}


bool CSqlDatabaseObjectDelegateCompBase::SetCollectionItemMetaInfoFromRecord(const QSqlRecord& record, idoc::IDocumentMetaInfo& metaInfo) const
{
	if (record.contains(QStringLiteral("Name"))){
		metaInfo.SetMetaInfo(idoc::IDocumentMetaInfo::MIT_TITLE, record.value(QStringLiteral("Name")));
	}

	if (record.contains(QStringLiteral("Description"))){
		metaInfo.SetMetaInfo(idoc::IDocumentMetaInfo::MIT_DESCRIPTION, record.value(QStringLiteral("Description")));
	}

	if (record.contains(QStringLiteral("Added"))){
		QDateTime insertionTime = record.value(QStringLiteral("Added")).toDateTime();

		metaInfo.SetMetaInfo(idoc::IDocumentMetaInfo::MIT_CREATION_TIME, insertionTime);
		metaInfo.SetMetaInfo(imtbase::IObjectCollection::MIT_INSERTION_TIME, insertionTime);
	}
	else if (record.contains(QStringLiteral("CreatedAt"))){
		metaInfo.SetMetaInfo(idoc::IDocumentMetaInfo::MIT_CREATION_TIME, record.value(QStringLiteral("CreatedAt")).toDateTime());
	}

	if (record.contains(QStringLiteral("LastModified"))){
		QDateTime lastModificationTime = record.value(QStringLiteral("LastModified")).toDateTime();

		metaInfo.SetMetaInfo(idoc::IDocumentMetaInfo::MIT_MODIFICATION_TIME, lastModificationTime);
		metaInfo.SetMetaInfo(imtbase::IObjectCollection::MIT_LAST_OPERATION_TIME, lastModificationTime);
	}

	else if (record.contains(QStringLiteral("TimeStamp"))){
		QDateTime lastModificationTime = record.value(QStringLiteral("TimeStamp")).toDateTime();

		metaInfo.SetMetaInfo(idoc::IDocumentMetaInfo::MIT_MODIFICATION_TIME, lastModificationTime);
		metaInfo.SetMetaInfo(imtbase::IObjectCollection::MIT_LAST_OPERATION_TIME, lastModificationTime);
	}

	if (record.contains(QStringLiteral("RevisionNumber"))){
		qlonglong revisionNumber = record.value(QStringLiteral("RevisionNumber")).toLongLong();

		metaInfo.SetMetaInfo(imtbase::ICollectionInfo::MIT_REVISION, revisionNumber);
	}

	if (record.contains(QStringLiteral("Checksum"))){
		int checksum = imtbase::narrow_cast<int>(record.value(QStringLiteral("Checksum")).toUInt());

		metaInfo.SetMetaInfo(idoc::IDocumentMetaInfo::MIT_CONTENT_CHECKSUM, checksum);
	}

	return true;
}


idoc::MetaInfoPtr CSqlDatabaseObjectDelegateCompBase::CreateObjectMetaInfo(const QByteArray& /*typeId*/) const
{
	return idoc::MetaInfoPtr(new idoc::CStandardDocumentMetaInfo);
}


QString CSqlDatabaseObjectDelegateCompBase::CreateBaseSelectionQuery(const iprm::IParamsSet& /*selectionParams*/) const
{
	return GetBaseSelectionQuery();
}


QString CSqlDatabaseObjectDelegateCompBase::CreateDistinctSelectionQuery(const QString& selectQuery, const iprm::IParamsSet& selectionParams) const
{
	if (IsSqliteDriver()){
		return selectQuery;
	}

	iprm::TParamsPtr<imtbase::IComplexCollectionFilter> complexFilterPtr(&selectionParams, QByteArrayLiteral("ComplexFilter"), false);
	if (!complexFilterPtr.IsValid()){
		return selectQuery;
	}

	QStringList distinctColumns;
	const imtbase::IComplexCollectionFilter::Fields& fields = complexFilterPtr->GetFields();
	for (const imtbase::IComplexCollectionFilter::FieldInfo& field : fields){
		if (field.metaInfo.isDistinct){
			distinctColumns << QuoteIdentifier(QString::fromUtf8(field.id));
		}
	}

	if (distinctColumns.isEmpty()){
		return selectQuery;
	}

	const QString distinctOn = QStringLiteral("DISTINCT ON (%1)").arg(distinctColumns.join(QStringLiteral(", ")));

	// DISTINCT ON goes right after the SELECT of the query, so that what the query selects (a column list, an EXCLUDE) stays
	// as it is. A query that is DISTINCT already, or does not begin with a SELECT, is wrapped, which leaves its columns only.
	static const QRegularExpression selectPattern(QStringLiteral(R"(^\s*SELECT\s+(?!DISTINCT\b))"), QRegularExpression::CaseInsensitiveOption);

	const QRegularExpressionMatch selectMatch = selectPattern.match(selectQuery);
	if (selectMatch.hasMatch()){
		return QStringLiteral("SELECT %1 %2").arg(distinctOn, selectQuery.mid(selectMatch.capturedLength()));
	}

	return QStringLiteral("SELECT %1 * FROM (%2) AS _distinct").arg(distinctOn, selectQuery);
}


bool CSqlDatabaseObjectDelegateCompBase::SetObjectMetaInfoFromRecord(const QSqlRecord& record, idoc::IDocumentMetaInfo& metaInfo) const
{
	return SetCollectionItemMetaInfoFromRecord(record, metaInfo);
}


bool CSqlDatabaseObjectDelegateCompBase::CreatePaginationQuery(int offset, int count, QByteArray& paginationQuery) const
{
	paginationQuery.clear();

	if (offset >= 0 && count > 0){
		if (IsSqliteDriver() || IsDuckDbDriver()){
			paginationQuery = QStringLiteral("LIMIT %1 OFFSET %2").arg(QString::number(count), QString::number(offset)).toUtf8();
		}
		else{
			paginationQuery = QStringLiteral("OFFSET %1 ROWS FETCH NEXT %2 ROWS ONLY").arg(QString::number(offset), QString::number(count)).toUtf8();
		}
	}

	return true;
}


bool CSqlDatabaseObjectDelegateCompBase::CreateFilterQuery(const iprm::IParamsSet& filterParams, QString& filterQuery) const
{
	if (imtbase::HasParameterOfAnotherType<imtcol::IObjectIdFilter>(filterParams, imtcol::IObjectIdFilter::PARAM_ID)
				|| imtbase::HasParameterOfAnotherType<imtbase::IComplexCollectionFilter>(filterParams, QByteArrayLiteral("ComplexFilter")))
	{
		return false;
	}

	QStringList conditions;
	if (!CreateTableFilterConditions(filterParams, conditions)){
		return false;
	}

	iprm::TParamsPtr<imtcol::IObjectIdFilter> objectIdFilterPtr(&filterParams, imtcol::IObjectIdFilter::PARAM_ID, false);
	if (objectIdFilterPtr.IsValid()){
		QString objectIdFilterQuery;
		if (!CreateObjectIdFilterQuery(*objectIdFilterPtr, objectIdFilterQuery)){
			return false;
		}

		conditions << objectIdFilterQuery;
	}

	iprm::TParamsPtr<imtbase::IComplexCollectionFilter> complexFilterParamPtr(&filterParams, QByteArrayLiteral("ComplexFilter"), false);
	if (complexFilterParamPtr.IsValid()){
		QString textFilterQuery;
		if (!CreateTextFilterQuery(*complexFilterParamPtr, textFilterQuery)){
			return false;
		}

		QString objectFilterQuery;
		if (!CreateObjectFilterQuery(*complexFilterParamPtr, objectFilterQuery)){
			return false;
		}

		QString timeFilterQuery;
		if (!CreateTimeFilterQuery(complexFilterParamPtr->GetTimeFilter(), timeFilterQuery)){
			return false;
		}

		conditions << textFilterQuery << objectFilterQuery << timeFilterQuery;
	}

	if (!CreateCustomFilterConditions(filterParams, conditions)){
		return false;
	}

	conditions.removeAll(QString());

	if (!conditions.isEmpty()){
		filterQuery = QStringLiteral(" WHERE (") + conditions.join(QStringLiteral(") AND (")) + ')';
	}

	return true;
}


bool CSqlDatabaseObjectDelegateCompBase::CreateObjectSetSelection(
			const iprm::IParamsSet& selectionParams,
			const QString& idColumn,
			QString& idSelectionQuery) const
{
	idSelectionQuery.clear();

	QString filterQuery;
	if (!CreateFilterQuery(selectionParams, filterQuery)){
		return false;
	}

	const QString baseSelectionQuery = CreateBaseSelectionQuery(selectionParams);
	if (baseSelectionQuery.isEmpty()){
		return false;
	}

	idSelectionQuery = QStringLiteral(R"(SELECT selection."%1" FROM (%2 %3) AS selection)")
				.arg(
							/*1*/ idColumn,
							/*2*/ baseSelectionQuery,
							/*3*/ filterQuery);

	return true;
}


bool CSqlDatabaseObjectDelegateCompBase::CreateTableFilterConditions(const iprm::IParamsSet& filterParams, QStringList& /*conditions*/) const
{
	// A plain table has no documents that a set operation takes.
	return !filterParams.GetParamIds().contains(imtcol::IDocumentCollectionFilter::SET_OPERATION_PARAM_ID);
}


bool CSqlDatabaseObjectDelegateCompBase::CreateObjectIdFilterQuery(
			const imtcol::IObjectIdFilter& objectIdFilter,
			QString& objectIdFilterQuery,
			const QString& objectIdExpression) const
{
	objectIdFilterQuery.clear();

	const imtcol::IObjectIdFilter::ConditionType conditionType = objectIdFilter.GetConditionType();
	const QByteArrayList objectIds = objectIdFilter.GetObjectIds();
	if (objectIds.isEmpty()){
		// An empty list with CT_NOT_IN excludes nothing; with CT_IN there is nothing to select, so the selection is not made.
		return conditionType == imtcol::IObjectIdFilter::CT_NOT_IN;
	}

	const QString objectIdColumn = objectIdExpression.isEmpty() ?
				QStringLiteral(R"("%1"."%2")").arg(*m_tableNameAttrPtr, *m_objectIdColumnAttrPtr) :
				objectIdExpression;

	objectIdFilterQuery = QStringLiteral("%1 %2 (%3)").arg(
				objectIdColumn,
				conditionType == imtcol::IObjectIdFilter::CT_IN ? QStringLiteral("IN") : QStringLiteral("NOT IN"),
				imtdb::SqlValueList(objectIds)
	);

	return true;
}


bool CSqlDatabaseObjectDelegateCompBase::CreateObjectFilterQuery(const imtbase::IComplexCollectionFilter& collectionFilter, QString& filterQuery) const
{
	const QString idColumn = QStringLiteral(R"("%1"."%2")").arg(QString::fromUtf8(*m_tableNameAttrPtr), QString::fromUtf8(*m_objectIdColumnAttrPtr));
	const QString entityIdExpression = IsSqliteDriver() ? idColumn : idColumn + QStringLiteral("::text");

	filterQuery = CreateComplexFilterQuery(collectionFilter, entityIdExpression);

	return true;
}


bool CSqlDatabaseObjectDelegateCompBase::CreateTextFilterQuery(const imtbase::IComplexCollectionFilter& collectionFilter, QString& textFilterQuery) const
{
	textFilterQuery.clear();

	QString textFilter = collectionFilter.GetTextFilter();
	if (textFilter.isEmpty()){
		return true;
	}

	const QString likePattern = CreateContainsPattern(textFilter);
	for (const imtbase::IComplexCollectionFilter::FieldInfo& info : collectionFilter.GetFields()){
		if (info.metaInfo.flags & imtbase::IComplexCollectionFilter::SO_TEXT_FILTER){
			if (!textFilterQuery.isEmpty()){
				textFilterQuery += QStringLiteral(" OR ");
			}

			textFilterQuery += QStringLiteral(R"("%1" ILIKE '%2' ESCAPE '!')").arg(info.id, likePattern);
		}
	}

	return true;
}


bool CSqlDatabaseObjectDelegateCompBase::CreateTimeFilterQuery(const imtbase::ITimeFilterParam& timeFilter, QString& timeFilterQuery, const QString& /*timeFieldId*/) const
{
	timeFilterQuery.clear();

	const QString column = GetCreationTimeColumn();
	if (column.isEmpty()){
		return true;
	}

	QDateTime begin;
	QDateTime end;
	GetTimeFilterBounds(timeFilter, QDateTime::currentDateTimeUtc(), begin, end);

	// The column is TEXT in SQLite and TIMESTAMP or TEXT in PostgreSQL: both sides are read as times, in UTC
	const bool isSqlite = IsSqliteDriver();
	const QString columnTime = isSqlite
				? QStringLiteral(R"(datetime("%1"))").arg(column)
				: QStringLiteral(R"(CAST("%1" AS TIMESTAMP))").arg(column);
	const QString timeFormat = QStringLiteral("yyyy-MM-dd HH:mm:ss");

	QStringList conditions;
	if (begin.isValid()){
		const QString beginText = begin.toUTC().toString(timeFormat);
		conditions << (isSqlite
					? QStringLiteral("%1 >= datetime('%2')").arg(columnTime, beginText)
					: QStringLiteral("%1 >= TIMESTAMP '%2'").arg(columnTime, beginText));
	}

	if (end.isValid()){
		const QString endText = end.toUTC().toString(timeFormat);
		conditions << (isSqlite
					? QStringLiteral("%1 < datetime('%2')").arg(columnTime, endText)
					: QStringLiteral("%1 < TIMESTAMP '%2'").arg(columnTime, endText));
	}

	timeFilterQuery = conditions.join(QStringLiteral(" AND "));

	return true;
}


QString CSqlDatabaseObjectDelegateCompBase::GetCreationTimeColumn() const
{
	return QString();
}


bool CSqlDatabaseObjectDelegateCompBase::CreateSortQuery(const imtbase::IComplexCollectionFilter& collectionFilter, QString& sortQuery) const
{
	sortQuery = CComplexCollectionFilterConverter::CreateSqlSortQuery(collectionFilter);

	return true;
}


QString CSqlDatabaseObjectDelegateCompBase::EncodeTextArgument(const QString& argument) const
{
	return SqlEncode(argument);
}


bool CSqlDatabaseObjectDelegateCompBase::IsSqliteDriver() const
{
	return m_databaseEngineCompPtr.IsValid() && m_databaseEngineCompPtr->GetDatabaseDriverId().compare(QByteArrayLiteral("QSQLITE"), Qt::CaseInsensitive) == 0;
}


bool CSqlDatabaseObjectDelegateCompBase::IsDuckDbDriver() const
{
	return m_databaseEngineCompPtr.IsValid() && m_databaseEngineCompPtr->GetDatabaseDriverId().compare(QByteArrayLiteral("DUCKDB"), Qt::CaseInsensitive) == 0;
}


QString CSqlDatabaseObjectDelegateCompBase::GetSchemaPrefix() const
{
	return m_tableSchemaAttrPtr.IsValid() ? QStringLiteral("%1.").arg(*m_tableSchemaAttrPtr) : QString();
}


bool CSqlDatabaseObjectDelegateCompBase::TableExists(const QString& tableName) const
{
	if (!m_databaseEngineCompPtr.IsValid()){
		return false;
	}

	QString driverId = m_databaseEngineCompPtr->GetDatabaseDriverId();
	QString tableExistsQuery;

	if (driverId == QByteArrayLiteral("QPSQL")){
		const QByteArray tableSchema = GetTableScheme();
		const QString schemaName = tableSchema.isEmpty() ? QStringLiteral("public") : tableSchema;

		tableExistsQuery = QStringLiteral("SELECT EXISTS (SELECT 1 FROM information_schema.tables WHERE table_schema = '%1' AND table_name = '%2');")
								.arg(schemaName, tableName);
	}
	else if (driverId.compare(QByteArrayLiteral("DUCKDB"), Qt::CaseInsensitive) == 0){
		const QByteArray tableSchema = GetTableScheme();
		const QString schemaName = tableSchema.isEmpty() ? QStringLiteral("main") : tableSchema;

		tableExistsQuery = QStringLiteral("SELECT EXISTS (SELECT 1 FROM information_schema.tables WHERE table_schema = '%1' AND table_name = '%2');")
								.arg(schemaName, tableName);
	}
	else if (IsSqliteDriver()){
		tableExistsQuery = QStringLiteral("SELECT EXISTS (SELECT 1 FROM sqlite_master WHERE type='table' AND name='%1');")
								.arg(tableName);
	}
	else{
		return false;
	}

	QSqlError sqlError;
	QSqlQuery sqlQuery = m_databaseEngineCompPtr->ExecSqlQuery(tableExistsQuery.toUtf8(), &sqlError);
	
	if (sqlError.type() != QSqlError::NoError){
		return false;
	}

	if (!sqlQuery.next()){
		return false;
	}

	return sqlQuery.value(0).toBool();
}


bool CSqlDatabaseObjectDelegateCompBase::CreateCustomFilterConditions(const iprm::IParamsSet& filterParams, QStringList& conditions) const
{
	conditions << CreateAdditionalFiltersQuery(filterParams);

	return true;
}


QString CSqlDatabaseObjectDelegateCompBase::CreateAdditionalFiltersQuery(const iprm::IParamsSet& /*filterParams*/) const
{
	return QString();
}


// reimplemented (icomp::CComponentBase)

void CSqlDatabaseObjectDelegateCompBase::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	if (!CreateTableIfNeeded()){
		SendWarningMessage(0, QT_TR_NOOP("Collection table auto-creation failed; see previous errors. Component initialization was stopped"));
	}

	// The tag filter joins both tables, which may not have been touched by the tag collections yet.
	if (IsTaggable() && m_databaseEngineCompPtr.IsValid()){
		ExecuteTableScript(QByteArrayLiteral("CreateTagAssignmentsTable.sql"), QString::fromUtf8(GetTagAssignmentsTableName()));
		ExecuteTableScript(QByteArrayLiteral("CreateCollectionTable.sql"), QString::fromUtf8(GetTagsTableName()));
	}
}


bool CSqlDatabaseObjectDelegateCompBase::CreateTableIfNeeded()
{
	const bool autoCreateTable = m_autoCreateTableAttrPtr.IsValid() ? *m_autoCreateTableAttrPtr : false;
	if (!autoCreateTable){
		return true;
	}

	if (!m_databaseEngineCompPtr.IsValid()){
		return false;
	}

	const QString tableName = QString::fromUtf8(GetTableName());
	if (tableName.isEmpty()){
		return false;
	}

	const QByteArray prerequisiteScriptPath = m_prerequisiteTableScriptPathAttrPtr.IsValid()
			? *m_prerequisiteTableScriptPathAttrPtr : QByteArray();
	if (!prerequisiteScriptPath.isEmpty() && !ExecuteTableScript(prerequisiteScriptPath, tableName)){
		return false;
	}

	if (TableExists(tableName)){
		return true;
	}

	const QByteArray scriptPath = m_createTableScriptPathAttrPtr.IsValid() ? *m_createTableScriptPathAttrPtr : QByteArray();
	if (scriptPath.isEmpty()){
		SendErrorMessage(0, QT_TR_NOOP("Table creation script path is empty"));
		return false;
	}

	return ExecuteTableScript(scriptPath, tableName);
}


bool CSqlDatabaseObjectDelegateCompBase::ExecuteTableScript(const QByteArray& scriptPath, const QString& tableName)
{
	QString resourcePath = QString::fromUtf8(scriptPath);
	if (!resourcePath.startsWith(QStringLiteral(":/"))){
		resourcePath = GetSqlResourcePath(*m_databaseEngineCompPtr, resourcePath);
	}

	QFile scriptFile(resourcePath);
	if (!scriptFile.open(QFile::ReadOnly)){
		SendErrorMessage(0, QString::fromUtf8(QT_TR_NOOP("Collection table creation script '%1' could not be loaded"))
								.arg(scriptFile.fileName()));
		return false;
	}

	QByteArray createTableQuery = scriptFile.readAll();
	scriptFile.close();

	QByteArray tableScheme = GetTableScheme();
	if (!tableScheme.isEmpty()){
		createTableQuery.replace(QByteArrayLiteral("${TableScheme}"), tableScheme);
	}
	else{
		createTableQuery.replace(QByteArrayLiteral("${TableScheme}"), QByteArrayLiteral("public"));
	}

	createTableQuery.replace(QByteArrayLiteral("${TableName}"), tableName.toUtf8());

	QSqlError sqlError;
	QByteArray executedQuery = createTableQuery;
	if (!IsSqliteDriver()){
		m_databaseEngineCompPtr->ExecSqlQuery(createTableQuery, &sqlError);
	}
	else{
		sqlError = QSqlError();
		const QList<QByteArray> statements = createTableQuery.split(';');
		for (QByteArray statement : statements){
			statement = statement.trimmed();
			if (statement.isEmpty()){
				continue;
			}

			executedQuery = statement;
			m_databaseEngineCompPtr->ExecSqlQuery(statement, &sqlError);
			if (sqlError.type() != QSqlError::NoError){
				break;
			}
		}
	}

	if (sqlError.type() != QSqlError::NoError){
		qCritical() << __FILE__ << __LINE__
					<< "\n\t| Table could not be created"
					<< "\n\t| Error: " << sqlError
					<< "\n\t| Query: " << executedQuery;

		SendErrorMessage(0, QString::fromUtf8(QT_TR_NOOP("\n\t| Table could not be created"
														"\n\t| Error: %1"
														"\n\t| Query: %2"))
								.arg(sqlError.text(), executedQuery));
		return false;
	}

	return true;
}


bool CSqlDatabaseObjectDelegateCompBase::IsTaggable() const
{
	return m_taggableEntityTypeAttrPtr.IsValid() && !(*m_taggableEntityTypeAttrPtr).isEmpty();
}


QString CSqlDatabaseObjectDelegateCompBase::CreateTagsColumnQuery(const QString& entityIdExpression) const
{
	if (!IsTaggable()){
		return QString();
	}

	const QString assignmentsTable = CreateTagTableReference(GetTagAssignmentsTableName());
	const QString tagsTable = CreateTagTableReference(GetTagsTableName());
	const QString entityType = SqlEncode(QString::fromUtf8(*m_taggableEntityTypeAttrPtr));

	if (IsSqliteDriver()){
		return QStringLiteral(R"sql(
				(SELECT json_group_array(json_object(
							'id', tag."DocumentId",
							'name', json_extract(tag."Document", '$.Name'),
							'color', json_extract(tag."Document", '$.Color'),
							'isSystem', json_extract(tag."Document", '$.IsSystem') IN (1, 'true')))
					FROM %1 AS assignment
					JOIN %2 AS tag ON tag."DocumentId" = assignment."TagId" AND tag."State" = 'Active'
					WHERE assignment."EntityType" = '%3' AND assignment."EntityId" = %4) AS "Tags")sql")
					.arg(assignmentsTable, tagsTable, entityType, entityIdExpression);
	}

	return QStringLiteral(R"sql(
			(SELECT json_agg(json_build_object(
						'id', tag."DocumentId",
						'name', tag."Document"->>'Name',
						'color', tag."Document"->>'Color',
						'isSystem', COALESCE(tag."Document"->>'IsSystem', 'false') = 'true')
						ORDER BY tag."Document"->>'Name')
				FROM %1 AS assignment
				JOIN %2 AS tag ON tag."DocumentId"::text = assignment."TagId" AND tag."State" = 'Active'
				WHERE assignment."EntityType" = '%3' AND assignment."EntityId" = %4) AS "Tags")sql")
				.arg(assignmentsTable, tagsTable, entityType, entityIdExpression);
}


QString CSqlDatabaseObjectDelegateCompBase::CreateComplexFilterQuery(
			const imtbase::IComplexCollectionFilter& collectionFilter,
			const QString& entityIdExpression,
			const std::function<void(QString&)>& postProcessor) const
{
	if (!IsTaggable()){
		CComplexCollectionFilterConverter::SqlContext sqlContext = CComplexCollectionFilterConverter::SC_POSTGRES;
		if (IsSqliteDriver()){
			sqlContext = CComplexCollectionFilterConverter::SC_GENERAL;
		}
		else if (IsDuckDbDriver()){
			sqlContext = CComplexCollectionFilterConverter::SC_DUCKDB;
		}

		QString filterQuery = CComplexCollectionFilterConverter::CreateSqlFilterQuery(collectionFilter, sqlContext);
		if (!filterQuery.isEmpty() && postProcessor){
			postProcessor(filterQuery);
		}

		return filterQuery;
	}

	CTagFilterSqlBuilder::Config config;
	config.assignmentsTable = CreateTagTableReference(GetTagAssignmentsTableName());
	config.tagsTable = CreateTagTableReference(GetTagsTableName());
	config.entityType = QString::fromUtf8(*m_taggableEntityTypeAttrPtr);
	config.entityIdExpression = entityIdExpression;
	config.isSqlite = IsSqliteDriver();
	config.isDuckDb = IsDuckDbDriver();

	return CTagFilterSqlBuilder::CreateFilterQuery(collectionFilter, config, postProcessor);
}


// private methods

QByteArray CSqlDatabaseObjectDelegateCompBase::GetTagAssignmentsTableName() const
{
	// An optional attribute left out of the registry is invalid; its default is not applied.
	return m_tagAssignmentsTableNameAttrPtr.IsValid() ? *m_tagAssignmentsTableNameAttrPtr : QByteArrayLiteral("TagAssignments");
}


QByteArray CSqlDatabaseObjectDelegateCompBase::GetTagsTableName() const
{
	return m_tagsTableNameAttrPtr.IsValid() ? *m_tagsTableNameAttrPtr : QByteArrayLiteral("Tags");
}


QString CSqlDatabaseObjectDelegateCompBase::CreateTagTableReference(const QByteArray& tableName) const
{
	if (m_tableSchemaAttrPtr.IsValid() && !(*m_tableSchemaAttrPtr).isEmpty()){
		return QStringLiteral(R"(%1."%2")").arg(QString::fromUtf8(*m_tableSchemaAttrPtr), QString::fromUtf8(tableName));
	}

	return QStringLiteral(R"("%1")").arg(QString::fromUtf8(tableName));
}


} // namespace imtdb
