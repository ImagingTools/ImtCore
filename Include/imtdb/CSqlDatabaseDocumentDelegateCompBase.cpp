// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdb/CSqlDatabaseDocumentDelegateCompBase.h>


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QFile>
#include <QtCore/QRegularExpression>
#include <QtCore/QRegularExpressionMatch>
#include <QtCore/QUuid>

// ACF includes
#include <istd/TOptDelPtr.h>
#include <istd/CSystem.h>
#include <istd/CCrcCalculator.h>
#include <imod/TModelWrap.h>
#include <iprm/CParamsSet.h>
#include <iprm/CIdParam.h>
#include <iprm/TParamsPtr.h>
#include <iprm/IIdParam.h>
#include <idoc/CStandardDocumentMetaInfo.h>

// ImtCore includes
#include <imtbase/COperationChanges.h>
#include <imtbase/imtbase.h>
#include <imtbase/ICollectionFilter.h>
#include <imtdb/CDocumentActionJournalQueries.h>
#include <imtdb/CComplexCollectionFilterConverter.h>
#include <imtdb/DocumentTableIndexes.h>
#include <imtdb/imtdb.h>
#include <imtcol/IObjectTypeIdFilter.h>
#include <imtbase/CComplexCollectionFilter.h>
#include <imtauth/IContractDocumentFilter.h>
#include <imtauth/ITenantFilterParam.h>


namespace imtdb
{

const QByteArray CSqlDatabaseDocumentDelegateCompBase::s_idColumn				 = QByteArrayLiteral("Id");
const QByteArray CSqlDatabaseDocumentDelegateCompBase::s_typeIdColumn			 = QByteArrayLiteral("TypeId");
const QByteArray CSqlDatabaseDocumentDelegateCompBase::s_documentIdColumn		 = QByteArrayLiteral("DocumentId");
const QByteArray CSqlDatabaseDocumentDelegateCompBase::s_nameColumn				 = QByteArrayLiteral("Name");
const QByteArray CSqlDatabaseDocumentDelegateCompBase::s_descriptionColumn		 = QByteArrayLiteral("Description");
const QByteArray CSqlDatabaseDocumentDelegateCompBase::s_documentColumn			 = QByteArrayLiteral("Document");
const QByteArray CSqlDatabaseDocumentDelegateCompBase::s_dataMetaInfoColumn		 = QByteArrayLiteral("DataMetaInfo");
const QByteArray CSqlDatabaseDocumentDelegateCompBase::s_addedColumn			 = QByteArrayLiteral("Added");
const QByteArray CSqlDatabaseDocumentDelegateCompBase::s_lastModifiedColumn		 = QByteArrayLiteral("TimeStamp");
const QByteArray CSqlDatabaseDocumentDelegateCompBase::s_stateColumn			 = QByteArrayLiteral("State");
const QByteArray CSqlDatabaseDocumentDelegateCompBase::s_revisionInfoColumn		 = QByteArrayLiteral("RevisionInfo");

const QByteArray CSqlDatabaseDocumentDelegateCompBase::s_ownerIdKey				 = QByteArrayLiteral("OwnerId");
const QByteArray CSqlDatabaseDocumentDelegateCompBase::s_ownerNameKey			 = QByteArrayLiteral("OwnerName");
const QByteArray CSqlDatabaseDocumentDelegateCompBase::s_operationDescriptionKey = QByteArrayLiteral("OperationDescription");
const QByteArray CSqlDatabaseDocumentDelegateCompBase::s_revisionNumberKey		 = QByteArrayLiteral("RevisionNumber");
const QByteArray CSqlDatabaseDocumentDelegateCompBase::s_checksumKey			 = QByteArrayLiteral("Checksum");

QSet<QString> CSqlDatabaseDocumentDelegateCompBase::s_filterableColumns ={
	s_typeIdColumn,
	s_documentIdColumn,
	s_nameColumn,
	s_descriptionColumn,
	s_stateColumn,
	s_addedColumn,
	s_lastModifiedColumn
};


// public methods

// reimplemented (icomp::CComponentBase)

void CSqlDatabaseDocumentDelegateCompBase::OnComponentCreated()
{
	BaseClass::OnComponentCreated();
	bool useTenantBindings = m_useTenantEntityBindingsAttrPtr.IsValid() ? *m_useTenantEntityBindingsAttrPtr : true;
	if (useTenantBindings){
		EnsureTenantBindingTableExists();
		EnsureDocumentShareTableExists();
		EnsureDocumentPublicationTableExists();
	}

	EnsureDocumentIndexes();
}


// reimplemented (imtdb::ISqlDatabaseObjectDelegate)

QByteArray CSqlDatabaseDocumentDelegateCompBase::GetCountQuery(const iprm::IParamsSet* paramsPtr) const
{
	const QString baseQuery = GetSelectionQuery(QByteArray(), 0, -1, paramsPtr);
	if (baseQuery.isEmpty()){
		return QByteArray();
	}

	return QStringLiteral("SELECT COUNT(*) FROM (%1) as t").arg(baseQuery).toUtf8();
}


QByteArray CSqlDatabaseDocumentDelegateCompBase::GetObjectIdFromRecord(const QSqlRecord& record) const
{
	const QString columnId = *m_objectIdColumnAttrPtr;
	if (!record.contains(columnId)){
		return QByteArray();
	}

	const QUuid objectId = record.value(columnId).toUuid();
	if(objectId.isNull()){
		return QByteArray();
	}

	return objectId.toByteArray(QUuid::WithoutBraces);
}


QByteArray CSqlDatabaseDocumentDelegateCompBase::GetSelectionQuery(
			const QByteArray& objectId,
			int offset,
			int count,
			const iprm::IParamsSet* paramsPtr) const
{
	if (!objectId.isEmpty()){
		return GetObjectSelectionQuery(objectId, paramsPtr);
	}

	QByteArray selectionQuery = BaseClass::GetSelectionQuery(objectId, offset, count, paramsPtr);

	/**
		The base class builds the whole selection: the WHERE, the ORDER BY and the paging. What follows only wraps it in
		DISTINCT ON, which SQLite does not have. A selection that failed stays empty and is not wrapped.
	*/
	if (selectionQuery.isEmpty() || IsSqliteDriver()){
		return selectionQuery;
	}

	if (paramsPtr != nullptr){
		const iprm::IParamsSet::Ids paramIds = paramsPtr->GetParamIds();
		if (paramIds.contains(QByteArrayLiteral("ComplexFilter"))){
			iprm::TParamsPtr<imtbase::CComplexCollectionFilter> complexFilterParamPtr(paramsPtr, QByteArrayLiteral("ComplexFilter"));
			if (complexFilterParamPtr.IsValid()){
				QByteArrayList fieldIds = complexFilterParamPtr->GetDistinctFieldsList();
	
				QString distinctString;
				Q_ASSERT(fieldIds.count() < 2);
				for (int i = 0; i < fieldIds.count(); i++){
					QString fieldId = fieldIds[i];

					const QByteArray& dataColumn = m_useDataMetaInfoAttrPtr.IsValid() && *m_useDataMetaInfoAttrPtr
														? s_dataMetaInfoColumn : s_documentColumn;
					fieldId = s_filterableColumns.contains(fieldId) ? QStringLiteral(R"("%1")").arg(fieldId) : CreateJsonExtractSql(dataColumn, fieldId);

					distinctString += i > 0 ? QStringLiteral(", %1").arg(fieldId) : fieldId;
				}

				if (!distinctString.isEmpty()){
					selectionQuery = QStringLiteral("SELECT DISTINCT ON (%1) * FROM (%2) as collectiondata").arg(distinctString, selectionQuery).toUtf8();
				}
			}
		}
	}

	return selectionQuery;
}


istd::IChangeableUniquePtr CSqlDatabaseDocumentDelegateCompBase::CreateObjectFromRecord(
			const QSqlRecord& record,
			const iprm::IParamsSet* /*paramsPtr*/) const
{
	if (!m_databaseEngineCompPtr.IsValid()){
		Q_ASSERT_X(false, "CSqlDatabaseDocumentDelegateCompBase::CreateObjectFromRecord", "No database engine was registered");

		return nullptr;
	}

	if (!m_documentFactoriesCompPtr.IsValid()){
		Q_ASSERT_X(false, "CSqlDatabaseDocumentDelegateCompBase::CreateObjectFromRecord", "No document factories were registered");

		return nullptr;
	}

	QByteArray typeId = GetObjectTypeIdFromRecord(record);

	istd::IChangeableUniquePtr documentPtr = CreateObject(typeId);
	if (!documentPtr.IsValid()){
		const QByteArray errorMessage = QStringLiteral("Document instance could not be created for the type: '%1'").arg(typeId).toUtf8();
		Q_ASSERT_X(false, "CSqlDatabaseDocumentDelegateCompBase::CreateObjectFromRecord", errorMessage.constData());

		return nullptr;
	}

	if (record.contains(s_documentColumn)){
		QByteArray documentContent = record.value(s_documentColumn).toByteArray();
		if (ReadDataFromMemory(typeId, documentContent, *documentPtr)){
			return documentPtr;
		}
	}

	return nullptr;
}


imtdb::IDatabaseObjectDelegate::NewObjectQuery CSqlDatabaseDocumentDelegateCompBase::CreateNewObjectQuery(
			const QByteArray& typeId,
			const QByteArray& proposedObjectId,
			const QString& objectName,
			const QString& objectDescription,
			const istd::IChangeable* valuePtr,
			const imtbase::IOperationContext* operationContextPtr) const
{
	NewObjectQuery retVal;

	istd::IChangeableUniquePtr documentInstancePtr;

	istd::TOptDelPtr<const istd::IChangeable> workingDocumentPtr;

	// If the document value is not null, use this for saving into the database. This is the use case 'Insert an existing document into the database':
	if (valuePtr != nullptr){
		workingDocumentPtr.SetPtr(valuePtr, false);
	}

	// Otherwise create a new document instance of the related type:
	else{
		documentInstancePtr = CreateObject(typeId);

		workingDocumentPtr.SetPtr(documentInstancePtr.GetPtr(), false);
	}

	if (!workingDocumentPtr.IsValid()){
		return retVal;
	}

	QByteArray objectId = proposedObjectId.isEmpty() ? QUuid::createUuid().toByteArray(QUuid::WithoutBraces) : proposedObjectId;

	retVal.query = PrepareInsertNewObjectQuery(
				typeId,
				objectId,
				objectName,
				objectDescription,
				*workingDocumentPtr,
				operationContextPtr,
				1);

	if (!retVal.query.isEmpty()){
		retVal.query.prepend(CreateDocumentActionEntryQuery(operationContextPtr, objectId, imtdb::IDocumentActionJournal::EO_CREATED).toUtf8());
	}

	// Only the creating organization owns the document; a revision saved by an organization it is shared with adds no binding
	if (!retVal.query.isEmpty() && operationContextPtr != nullptr){
		const QByteArray bindingQuery = CreateTenantBindingInsertQuery(operationContextPtr->GetTenantId(), objectId, operationContextPtr);
		if (InsertTenantBindingBeforeDocument()){
			retVal.query.prepend(bindingQuery);
		}
		else{
			retVal.query += bindingQuery;
		}
	}

	retVal.objectName = objectName;
	
	return retVal;
}


QByteArray CSqlDatabaseDocumentDelegateCompBase::CreateDeleteObjectsQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const imtbase::ICollectionInfo::Ids& objectIds,
			const imtbase::IOperationContext* operationContextPtr) const
{
	if (objectIds.isEmpty()){
		return QByteArray();
	}

	// The entries are written before the documents are disabled: they select the active revisions
	QString entriesQuery;
	for (const QByteArray& objectId: objectIds){
		entriesQuery += CreateDocumentActionEntryQuery(operationContextPtr, objectId, imtdb::IDocumentActionJournal::EO_REMOVED);
	}

	QString schemaPrefix;
	if (m_tableSchemaAttrPtr.IsValid()){
		schemaPrefix = QStringLiteral("%1.").arg(*m_tableSchemaAttrPtr);
	}

	const QString quotedIds = SqlValueList(objectIds);
	QString query = 
		QStringLiteral(R"(UPDATE %1 "%2" SET "%3" = 'Disabled' WHERE "%3" = 'Active' AND "%4" IN (%5);)")
					.arg(
								/*1*/ schemaPrefix,
								/*2*/ *m_tableNameAttrPtr,
								/*3*/ s_stateColumn,
								/*4*/ s_documentIdColumn,
								/*5*/ quotedIds);

	QByteArray bindingDeleteQuery = CreateTenantBindingDeleteQuery(objectIds);
	if (!bindingDeleteQuery.isEmpty()){
		query += bindingDeleteQuery;
	}

	query += CreateDocumentShareDeleteQuery(quotedIds);
	query += CreateDocumentPublicationDeleteQuery(quotedIds);

	return (entriesQuery + query).toUtf8();
}


QByteArray CSqlDatabaseDocumentDelegateCompBase::CreateDeleteObjectSetQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const iprm::IParamsSet* paramsPtr,
			const imtbase::IOperationContext* operationContextPtr) const
{
	QString schemaPrefix;
	if (m_tableSchemaAttrPtr.IsValid()){
		schemaPrefix = QStringLiteral("%1.").arg(*m_tableSchemaAttrPtr);
	}

	QString idSelectionQuery;
	if (paramsPtr == nullptr){
		idSelectionQuery = QStringLiteral(R"(SELECT "%1" FROM %2"%3" WHERE "%4" = 'Active')")
					.arg(
								/*1*/ s_documentIdColumn,
								/*2*/ schemaPrefix,
								/*3*/ *m_tableNameAttrPtr,
								/*4*/ s_stateColumn);
	}
	else if (!CreateDocumentSetSelection(*paramsPtr, imtcol::IDocumentCollectionFilter::DS_ACTIVE, idSelectionQuery)){
		return QByteArray();
	}

	/**
		The IDs of the set are put aside before anything is changed: the tenant condition of the selection looks into the
		bindings and the shares that go with the documents. The table of the IDs is temporary, it belongs to the
		connection; one left by a failed removal outside of a transaction goes first.
	*/
	const QString setTableName = QStringLiteral(R"(%1"ObjectSetIds")")
				.arg((IsSQLite() || IsDuckDbDriver()) ? QStringLiteral("temp.") : QStringLiteral("pg_temp."));
	const QString setIdSelection = QStringLiteral(R"(SELECT "%1" FROM %2)").arg(s_documentIdColumn, setTableName);
	const QString setIdTextSelection = QStringLiteral(R"(SELECT %1 FROM %2 as root)").arg(GetDocumentIdTextExpression(), setTableName);

	QByteArray retVal = QStringLiteral(R"(DROP TABLE IF EXISTS %1;CREATE TEMPORARY TABLE "ObjectSetIds" AS %2;)")
				.arg(setTableName, idSelectionQuery).toUtf8();
	retVal.prepend(CreateUnrecordedDocumentActionEntryQuery(operationContextPtr).toUtf8());

	retVal += QStringLiteral(R"(UPDATE %1"%2" SET "%3" = 'Disabled' WHERE "%3" = 'Active' AND "%4" IN (%5);)")
				.arg(
							/*1*/ schemaPrefix,
							/*2*/ *m_tableNameAttrPtr,
							/*3*/ s_stateColumn,
							/*4*/ s_documentIdColumn,
							/*5*/ setIdSelection).toUtf8();

	retVal += CreateDocumentShareDeleteQuery(setIdTextSelection);
	retVal += CreateDocumentPublicationDeleteQuery(setIdTextSelection);

	const bool useTenantBindings = m_useTenantEntityBindingsAttrPtr.IsValid() ? *m_useTenantEntityBindingsAttrPtr : true;
	if (useTenantBindings){
		retVal += QStringLiteral(R"(DELETE FROM %1 WHERE "EntityType" = '%2' AND "EntityId" IN (%3);)")
					.arg(
								/*1*/ CreateTenantBindingTableName(),
								/*2*/ SqlEncode(GetTableName()),
								/*3*/ setIdTextSelection).toUtf8();
	}

	retVal += QStringLiteral("DROP TABLE %1;").arg(setTableName).toUtf8();

	return retVal;
}


QByteArray CSqlDatabaseDocumentDelegateCompBase::CreateRestoreObjectsQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const imtbase::ICollectionInfo::Ids& objectIds,
			const imtbase::IOperationContext* operationContextPtr) const
{
	if (objectIds.isEmpty()){
		return QByteArray();
	}

	const QString quotedIds = SqlValueList(objectIds);

	QString schemaPrefix;
	if (m_tableSchemaAttrPtr.IsValid()){
		schemaPrefix = QStringLiteral("%1.").arg(*m_tableSchemaAttrPtr);
	}

	QString entriesQuery;
	for (const QByteArray& objectId: objectIds){
		entriesQuery += CreateDocumentActionEntryQuery(operationContextPtr, objectId, imtdb::IDocumentActionJournal::EO_RESTORED);
	}

	return entriesQuery.toUtf8() + QStringLiteral(R"(
				UPDATE %1 "%2"
				SET "%3" = 'Active'
				WHERE "%4" IN (%5)
				AND "State" = 'Disabled';)")
				.arg(
					/*1*/ schemaPrefix,
					/*2*/ *m_tableNameAttrPtr,
					/*3*/ s_stateColumn,
					/*4*/ s_documentIdColumn,
					/*5*/ quotedIds
			).toUtf8();
}


QByteArray CSqlDatabaseDocumentDelegateCompBase::CreateRestoreObjectSetQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const iprm::IParamsSet* paramsPtr,
			const imtbase::IOperationContext* operationContextPtr) const
{
	QString setCondition;
	if (paramsPtr != nullptr){
		QString idSelectionQuery;
		if (!CreateDocumentSetSelection(*paramsPtr, imtcol::IDocumentCollectionFilter::DS_DISABLED, idSelectionQuery)){
			return QByteArray();
		}

		setCondition = QStringLiteral(R"( AND "%1" IN (%2))").arg(s_documentIdColumn, idSelectionQuery);
	}

	QString schemaPrefix;
	if (m_tableSchemaAttrPtr.IsValid()){
		schemaPrefix = QStringLiteral("%1.").arg(*m_tableSchemaAttrPtr);
	}

	QByteArray retVal = CreateUnrecordedDocumentActionEntryQuery(operationContextPtr).toUtf8() +
				QStringLiteral(R"(UPDATE %1"%2" SET "%3" = 'Active' WHERE "%3" = 'Disabled'%4)")
				.arg(
							/*1*/ schemaPrefix,
							/*2*/ *m_tableNameAttrPtr,
							/*3*/ s_stateColumn,
							/*4*/ setCondition).toUtf8();

	return retVal;
}


QByteArray CSqlDatabaseDocumentDelegateCompBase::CreateUpdateObjectQuery(
			const imtbase::IObjectCollection& collection,
			const QByteArray& objectId,
			const istd::IChangeable& object,
			const imtbase::IOperationContext* operationContextPtr,
			bool /*useExternDelegate*/) const
{
	// Get number of the revisions of the document in the database:
	QString schemaPrefix;
	if (m_tableSchemaAttrPtr.IsValid()){
		schemaPrefix = QStringLiteral("%1.").arg(*m_tableSchemaAttrPtr);
	}
	QByteArray countRevisionsQuery = 
				QStringLiteral(R"((SELECT MAX(%1) + 1 FROM %2 "%3" as root WHERE "%4" = '%5'))").arg(
							/*1*/ CreateJsonExtractSql(s_revisionInfoColumn, s_revisionNumberKey, QMetaType::Int),
							/*2*/ schemaPrefix,
							/*3*/ *m_tableNameAttrPtr,
							/*4*/ s_documentIdColumn,
							/*5*/ EscapeSql(QString::fromUtf8(objectId))
					).toUtf8();

	RawSqlExpression sqlExpression;
	sqlExpression.sql = countRevisionsQuery;

	QByteArray retVal;

	QByteArray typeId = collection.GetObjectTypeId(objectId);
	QString objectName = collection.GetElementInfo(objectId, imtbase::ICollectionInfo::EIT_NAME).toString();
	QString objectDescription = collection.GetElementInfo(objectId, imtbase::ICollectionInfo::EIT_DESCRIPTION).toString();
	if (typeId.isEmpty()){
		return retVal;
	}

	retVal = PrepareInsertNewObjectQuery(
				typeId, objectId, objectName, objectDescription, object, operationContextPtr, QVariant::fromValue(sqlExpression));
	if (!retVal.isEmpty()){
		// Written before the new revision: the entry reads the active revision as the revision before the change
		retVal.prepend(CreateDocumentActionEntryQuery(operationContextPtr, objectId, imtdb::IDocumentActionJournal::EO_UPDATED).toUtf8());
	}

	return retVal;
}


QByteArray CSqlDatabaseDocumentDelegateCompBase::CreateRenameObjectQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const QByteArray& objectId,
			const QString& newObjectName,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	QString schemaPrefix;
	if (m_tableSchemaAttrPtr.IsValid()){
		schemaPrefix = QStringLiteral("%1.").arg(*m_tableSchemaAttrPtr);
	}
	// Only the current revision is renamed, older revisions keep the name they were stored with.
	QByteArray retVal = QStringLiteral(R"(UPDATE %1 "%2" SET "%3" = '%4' WHERE "%5" = '%6' AND "%7" <> 'InActive';)")
						.arg(
							/*1*/ schemaPrefix,
							/*2*/ *m_tableNameAttrPtr,
							/*3*/ s_nameColumn,
							/*4*/ SqlEncode(newObjectName),
							/*5*/ s_documentIdColumn,
							/*6*/ EscapeSql(QString::fromUtf8(objectId)),
							/*7*/ s_stateColumn
						).toUtf8();

	return retVal;
}


QByteArray CSqlDatabaseDocumentDelegateCompBase::CreateDescriptionObjectQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const QByteArray& objectId,
			const QString& description,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	QString schemaPrefix;
	if (m_tableSchemaAttrPtr.IsValid()){
		schemaPrefix = QStringLiteral("%1.").arg(*m_tableSchemaAttrPtr);
	}
	// Only the current revision is changed, older revisions keep the description they were stored with.
	QByteArray retVal = QStringLiteral(R"(UPDATE %1 "%2" SET "%3" = '%4' WHERE "%5" = '%6' AND "%7" <> 'InActive';)")
						.arg(
							/*1*/ schemaPrefix,
							/*2*/ *m_tableNameAttrPtr,
							/*3*/ s_descriptionColumn,
							/*4*/ SqlEncode(description),
							/*5*/ s_documentIdColumn,
							/*6*/ EscapeSql(QString::fromUtf8(objectId)),
							/*7*/ s_stateColumn
						).toUtf8();

	return retVal;
}


QByteArray CSqlDatabaseDocumentDelegateCompBase::GetSelectionByMetaInfoQuery(
			const QByteArray& metaInfoId,
			const QVariant& metaInfoValue) const
{
	QString schemaPrefix;
	if (m_tableSchemaAttrPtr.IsValid()){
		schemaPrefix = QStringLiteral("%1.").arg(*m_tableSchemaAttrPtr);
	}
	return QStringLiteral(R"(SELECT * FROM %1 "%2" WHERE ("%3" = 'Active') AND %4 = '%5';)")
			.arg(
				/*1*/ schemaPrefix,
				/*2*/ *m_tableNameAttrPtr,
				/*3*/ s_stateColumn,
				/*4*/ CreateJsonExtractSql(s_dataMetaInfoColumn, metaInfoId),
				/*5*/ EscapeSql(QString::fromUtf8(metaInfoValue.toByteArray()))
			).toUtf8();
}


QByteArray CSqlDatabaseDocumentDelegateCompBase::CreateUpdateMetaInfoQuery(const QSqlRecord& record) const
{
	istd::IChangeableUniquePtr objectPtr = CreateObjectFromRecord(record);
	if (!objectPtr.IsValid()){
		return QByteArray();
	}

	QByteArray objectId = imtdb::VariantToByteArray(record.value(s_documentIdColumn));
	QByteArray typeId = imtdb::VariantToByteArray(record.value(s_typeIdColumn));

	QByteArray metaInfoRepresentation = QByteArrayLiteral("{}");

	if (m_metaInfoCreatorCompPtr.IsValid()){
		idoc::MetaInfoPtr metaInfoPtr = CreateObjectMetaInfo(typeId);
		if (metaInfoPtr.IsValid()){
			if (m_jsonBasedMetaInfoDelegateCompPtr.IsValid()){
				if (!m_jsonBasedMetaInfoDelegateCompPtr->ToJsonRepresentation(*metaInfoPtr.GetPtr(), metaInfoRepresentation, typeId)){
					SendErrorMessage(0, "Meta information could not be converted to the JSON-based representation");

					return QByteArray();
				}
			}
		}
	}

	QString schemaPrefix;
	if (m_tableSchemaAttrPtr.IsValid()){
		schemaPrefix = QStringLiteral("%1.").arg(*m_tableSchemaAttrPtr);
	}

	QByteArray query = QStringLiteral(R"(UPDATE %1 "%2" SET "%3" = '%4' WHERE "%5" = 'Active' AND "%6" = '%7';)")
						.arg(
							/*1*/ schemaPrefix,
							/*2*/ *m_tableNameAttrPtr,
							/*3*/ s_dataMetaInfoColumn,
							/*4*/ SqlEncode(metaInfoRepresentation),
							/*5*/ s_stateColumn,
							/*6*/ s_documentIdColumn,
							/*7*/ EscapeSql(QString::fromUtf8(objectId))
						).toUtf8();

	return query;
}


bool CSqlDatabaseDocumentDelegateCompBase::GetRevisionState(const QByteArray& objectId, imtbase::IUpdateRevisionBase::RevisionState& state) const
{
	state = imtbase::IUpdateRevisionBase::RevisionState();

	if (!m_databaseEngineCompPtr.IsValid() || !m_tableNameAttrPtr.IsValid()){
		return false;
	}

	if (objectId.isEmpty()){
		return true;
	}

	QString schemaPrefix;
	if (m_tableSchemaAttrPtr.IsValid()){
		schemaPrefix = QStringLiteral("%1.").arg(*m_tableSchemaAttrPtr);
	}

	const QString revisionExpression = CreateJsonExtractSql(s_revisionInfoColumn, s_revisionNumberKey, QMetaType::Int);

	const QByteArray query = QStringLiteral(
				R"(SELECT (SELECT MAX(%1) FROM %2"%3" WHERE "%4" = '%5') AS "LastRevision", )"
				R"((SELECT MAX(%1) FROM %2"%3" WHERE "%4" = '%5' AND "%6" <> 'InActive') AS "CurrentRevision", )"
				R"((SELECT MAX(CASE WHEN "%6" = 'Disabled' THEN 1 ELSE 0 END) FROM %2"%3" WHERE "%4" = '%5' AND "%6" <> 'InActive') AS "IsCurrentDisabled";)")
				.arg(
					/*1*/ revisionExpression,
					/*2*/ schemaPrefix,
					/*3*/ *m_tableNameAttrPtr,
					/*4*/ s_documentIdColumn,
					/*5*/ EscapeSql(QString::fromUtf8(objectId)),
					/*6*/ s_stateColumn
				).toUtf8();

	QSqlError sqlError;
	QSqlQuery sqlQuery = m_databaseEngineCompPtr->ExecSqlQuery(query, &sqlError);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, QStringLiteral("Revisions of the document '%1' could not be read: %2").arg(QString::fromUtf8(objectId), sqlError.text()), "Database collection");

		return false;
	}

	if (!sqlQuery.next()){
		SendErrorMessage(0, QStringLiteral("Revisions of the document '%1' could not be read: no result").arg(QString::fromUtf8(objectId)), "Database collection");

		return false;
	}

	const QSqlRecord record = sqlQuery.record();
	const QVariant lastRevision = record.value(QStringLiteral("LastRevision"));
	const QVariant currentRevision = record.value(QStringLiteral("CurrentRevision"));
	if (!lastRevision.isNull()){
		state.lastRevision = lastRevision.toLongLong();
	}
	if (!currentRevision.isNull()){
		state.currentRevision = currentRevision.toLongLong();
	}
	state.isCurrentActive = (record.value(QStringLiteral("IsCurrentDisabled")).toInt() != 1);

	return true;
}


// reimplemented (imtbase::IRevisionController)

imtbase::IRevisionController::RevisionInfoList CSqlDatabaseDocumentDelegateCompBase::GetRevisionInfoList(
			const imtbase::IObjectCollection& /*collection*/,
			const QByteArray& objectId) const
{
	imtbase::IRevisionController::RevisionInfoList revisionInfoList;

	if (!m_databaseEngineCompPtr.IsValid()){
		return imtbase::IRevisionController::RevisionInfoList();
	}

	if (objectId.isEmpty()){
		return imtbase::IRevisionController::RevisionInfoList();
	}

	iprm::CParamsSet filterParams;
	imtcol::CDocumentCollectionFilter documentFilter;
	documentFilter.SetDocumentId(objectId);
	documentFilter.AddDocumentState(imtcol::IDocumentCollectionFilter::DS_ACTIVE);
	documentFilter.AddDocumentState(imtcol::IDocumentCollectionFilter::DS_INACTIVE);
	filterParams.SetEditableParameter("DocumentFilter", &documentFilter);

	QByteArray query = GetSelectionQuery(objectId, 0, -1, &filterParams);

	QSqlError sqlError;
	QSqlQuery sqlQuery = m_databaseEngineCompPtr->ExecSqlQuery(query, &sqlError);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "Database collection");

		return imtbase::IRevisionController::RevisionInfoList();
	}

	while (sqlQuery.next()){
		QSqlRecord revisionRecord = sqlQuery.record();
		RevisionInfo revisionInfo;

		if (revisionRecord.contains(s_revisionInfoColumn)){
			QByteArray revisionValueJson = revisionRecord.value(s_revisionInfoColumn).toByteArray();
			QJsonObject infoData = QJsonDocument::fromJson(revisionValueJson).object();
			revisionInfo.revision = infoData.value(s_revisionNumberKey).toInt();
			revisionInfo.user = infoData.value(s_ownerNameKey).toString();

			QJsonValue operationDescriptionValue = infoData.value(s_operationDescriptionKey);
			if (operationDescriptionValue.isObject()){
				QJsonObject operationObj = operationDescriptionValue.toObject();

				revisionInfo.comment = QJsonDocument(operationObj).toJson();
				revisionInfo.changes = QJsonDocument(operationObj).toJson(QJsonDocument::Compact);
			}
			else{
				revisionInfo.comment = infoData.value(s_operationDescriptionKey).toString();

				// The changelog is stored as JSON text; a plain description is not a changelog.
				const QByteArray description = revisionInfo.comment.toUtf8().trimmed();
				if (description.startsWith('{') && QJsonDocument::fromJson(description).isObject()){
					revisionInfo.changes = description;
				}
			}
		}

		if (revisionRecord.contains(s_lastModifiedColumn)){
			revisionInfo.timestamp = revisionRecord.value(s_lastModifiedColumn).toDateTime();
		}

		if (revisionRecord.contains(s_stateColumn)){
			revisionInfo.isRevisionAvailable = (revisionRecord.value(s_stateColumn).toString() == QStringLiteral("Active") || revisionRecord.value(s_stateColumn).toString() == QStringLiteral("Disabled"));
		}

		// Saving a new revision marks the previous rows inactive, but their payload stays in the table
		// and GetRevisionData loads it whatever the state.
		revisionInfo.isDataAvailable = true;

		revisionInfoList.push_back(revisionInfo);
	}

	return revisionInfoList;
}


int CSqlDatabaseDocumentDelegateCompBase::BackupRevision(
			const imtbase::IObjectCollection& /*collection*/,
			const imtbase::ICollectionInfo::Id& /*objectId*/,
			const QString& /*userComment*/) const
{
	return -1;
}


bool CSqlDatabaseDocumentDelegateCompBase::RestoreRevision(
			imtbase::IObjectCollection& collection,
			const imtbase::ICollectionInfo::Id& objectId,
			int revision) const
{
	if (!m_databaseEngineCompPtr.IsValid()){
		return false;
	}

	istd::IChangeable::ChangeSet changeSet(imtbase::IObjectCollection::CF_OBJECT_DATA_CHANGED);
	changeSet.SetChangeInfo(imtbase::IObjectCollection::CN_OBJECT_DATA_CHANGED, objectId);

	istd::CChangeNotifier changeNotifier(&collection, &changeSet);

	QString schemaPrefix;
	if (m_tableSchemaAttrPtr.IsValid()){
		schemaPrefix = QStringLiteral("%1.").arg(*m_tableSchemaAttrPtr);
	}

	// Only the current row is deactivated, see PrepareInsertNewObjectQuery()
	QByteArray query = QStringLiteral(R"(UPDATE %1 "%2" SET "%3" = 'InActive' WHERE "%4" = '%5' AND "%3" <> 'InActive';)")
			.arg(
						/*1*/ schemaPrefix,
						/*2*/ *m_tableNameAttrPtr,
						/*3*/ s_stateColumn,
						/*4*/ s_documentIdColumn,
						/*5*/ EscapeSql(QString::fromUtf8(objectId))).toUtf8();

	query += QStringLiteral(R"(UPDATE %1 "%2" SET "%3" = 'Active' WHERE "%4" = '%5' AND %6 = %7;)")
				.arg(
							/*1*/ schemaPrefix,
							/*2*/ *m_tableNameAttrPtr,
							/*3*/ s_stateColumn,
							/*4*/ s_documentIdColumn,
							/*5*/ EscapeSql(QString::fromUtf8(objectId)),
							/*6*/ CreateJsonExtractSql(s_revisionInfoColumn, s_revisionNumberKey, QMetaType::Int),
							/*7*/ QString::number(revision)).toUtf8();

	if (!m_databaseEngineCompPtr->BeginTransaction()){
		changeNotifier.Abort();
		return false;
	}

	const QStringList statements = imtdb::SplitSqlStatements(QString::fromUtf8(query));
	for (const QString& statement : statements){
		if (statement.isEmpty()){
			continue;
		}

		QSqlError sqlError;
		m_databaseEngineCompPtr->ExecSqlQuery(statement.toUtf8(), &sqlError);
		if (sqlError.type() != QSqlError::NoError){
			m_databaseEngineCompPtr->CancelTransaction();
			changeNotifier.Abort();
			SendErrorMessage(0, sqlError.text(), "Database collection");
			return false;
		}
	}

	if (!m_databaseEngineCompPtr->FinishTransaction()){
		m_databaseEngineCompPtr->CancelTransaction();
		changeNotifier.Abort();
		return false;
	}

	return true;
}


bool CSqlDatabaseDocumentDelegateCompBase::ExportRevision(
			const imtbase::IObjectCollection& /*collection*/,
			const imtbase::ICollectionInfo::Id& /*objectId*/,
			int /*revision*/,
			const QString& /*filePath*/) const
{
	return false;
}


bool CSqlDatabaseDocumentDelegateCompBase::GetRevisionData(
			const imtbase::IObjectCollection& /*collection*/,
			const imtbase::ICollectionInfo::Id& objectId,
			int revision,
			istd::IChangeableSharedPtr& dataPtr,
			idoc::MetaInfoPtr& dataMetaInfoPtr) const
{
	dataPtr.Reset();
	dataMetaInfoPtr.Reset();
	if (!m_databaseEngineCompPtr.IsValid() || objectId.isEmpty() || revision <= 0) {
		return false;
	}

	const QString revisionExtractSql = CreateJsonExtractSql(s_revisionInfoColumn, s_revisionNumberKey, QMetaType::Int);
	if (revisionExtractSql.isEmpty()) {
		return false;
	}

	QString schemaPrefix;
	if (m_tableSchemaAttrPtr.IsValid()) {
		schemaPrefix = QStringLiteral("%1.").arg(*m_tableSchemaAttrPtr);
	}

	const QByteArray query = QStringLiteral(
		R"(SELECT * FROM %1"%2" WHERE "%3" = '%4' AND %5 = %6;)" )
				.arg(
					schemaPrefix,
					QString::fromUtf8(*m_tableNameAttrPtr),
					QString::fromUtf8(s_documentIdColumn),
					SqlEncode(QString::fromUtf8(objectId)),
					revisionExtractSql,
					QString::number(revision))
					.toUtf8();

	QSqlError sqlError;
	QSqlQuery sqlQuery = m_databaseEngineCompPtr->ExecSqlQuery(query, &sqlError);
	if (sqlError.type() != QSqlError::NoError || !sqlQuery.next()) {
		return false;
	}

	const QSqlRecord record = sqlQuery.record();
	dataPtr.FromUnique(CreateObjectFromRecord(record));
	if (!dataPtr.IsValid()) {
		return false;
	}

	idoc::MetaInfoPtr collectionItemMetaInfoPtr;
	if (!CreateObjectInfoFromRecord(record, dataMetaInfoPtr, collectionItemMetaInfoPtr)) {
		dataPtr.Reset();
		dataMetaInfoPtr.Reset();
		return false;
	}

	return true;
}


bool CSqlDatabaseDocumentDelegateCompBase::DeleteRevision(
			imtbase::IObjectCollection& collection,
			const imtbase::ICollectionInfo::Id& objectId,
			int revision) const
{
	QString schemaPrefix;
	if (m_tableSchemaAttrPtr.IsValid()){
		schemaPrefix = QStringLiteral("%1.").arg(*m_tableSchemaAttrPtr);
	}
	QByteArray checkCurrentRevisionQuery = QStringLiteral(R"(SELECT * FROM %1 "%2" WHERE "%3" = '%4' AND "%5" = 'Active';)")
				.arg(
							/*1*/ schemaPrefix,
							/*2*/ *m_tableNameAttrPtr,
							/*3*/ s_documentIdColumn,
							/*4*/ EscapeSql(QString::fromUtf8(objectId)),
							/*5*/ s_stateColumn).toUtf8();

	QSqlError sqlError;
	QSqlQuery sqlQuery = m_databaseEngineCompPtr->ExecSqlQuery(checkCurrentRevisionQuery, &sqlError);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "Database collection");

		return false;
	}

	if (!sqlQuery.next()){
		return false;
	}

	QSqlRecord revisionRecord = sqlQuery.record();

	int currentRevision = -1;

	if (revisionRecord.contains(s_revisionInfoColumn)){
		QByteArray revisionValueJson = revisionRecord.value(s_revisionInfoColumn).toByteArray();
		QJsonObject infoData = QJsonDocument::fromJson(revisionValueJson).object();
		currentRevision = infoData.value(s_revisionNumberKey).toInt();
	}

	if (currentRevision == revision){
		SendErrorMessage(0, QStringLiteral("Unable to delete revision '%1' for document '%2'. Error: Revision '%1' is active").arg(QString::number(revision), objectId), "Database collection");
		return false;
	}

	QByteArray query = QStringLiteral(R"(DELETE  FROM %1 "%2" WHERE "%3" = '%4' AND %5 = %6;)")
						.arg(
							/*1*/ schemaPrefix,
							/*2*/ *m_tableNameAttrPtr,
							/*3*/ s_documentIdColumn,
							/*4*/ EscapeSql(QString::fromUtf8(objectId)),
							/*5*/ CreateJsonExtractSql(s_revisionInfoColumn, s_revisionNumberKey, QMetaType::Int),
							/*6*/ QString::number(revision))
						.toUtf8();
	
	sqlQuery = m_databaseEngineCompPtr->ExecSqlQuery(query, &sqlError);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "Database collection");

		return false;
	}

	istd::IChangeable::ChangeSet changeSet(imtbase::IObjectCollection::CF_OBJECT_DATA_CHANGED);
	changeSet.SetChangeInfo(imtbase::IObjectCollection::CN_OBJECT_DATA_CHANGED, objectId);

	istd::CChangeNotifier changeNotifier(&collection, &changeSet);

	return true;
}


// reimplemented (imtdb::IDependentMetaInfoController)

bool CSqlDatabaseDocumentDelegateCompBase::UpdateDependentMetaInfo(const DependentMetaInfo& metaInfo) const
{
	if (!m_databaseEngineCompPtr.IsValid()){
		Q_ASSERT(false);
		return false;
	}

	if (metaInfo.metaInfoIds.size() != metaInfo.metaInfoValues.size()){
		return false;
	}

	QString tableName = GetTableName();

	QString schemaPrefix;
	if (m_tableSchemaAttrPtr.IsValid()){
		schemaPrefix = QStringLiteral("%1.").arg(*m_tableSchemaAttrPtr);
	}

	QString query = QStringLiteral(R"(UPDATE %1 "%2" SET "%3" = )").arg(schemaPrefix, tableName, s_dataMetaInfoColumn);

	QString jsonbUpdate = QStringLiteral(R"("%1")").arg(s_dataMetaInfoColumn);

	for (int i = 0; i < metaInfo.metaInfoIds.size(); i++){
		jsonbUpdate = QStringLiteral("jsonb_set(%1, '{%2}', to_jsonb(%3))").arg(jsonbUpdate, metaInfo.metaInfoIds[i], metaInfo.metaInfoValues[i]);
	}

	query += jsonbUpdate + QStringLiteral(" WHERE %1 = '%2';").arg(CreateJsonExtractSql(s_dataMetaInfoColumn, metaInfo.dependentKey), EscapeSql(metaInfo.objectId));

	QSqlError sqlError;
	m_databaseEngineCompPtr->ExecSqlQuery(query.toUtf8(), &sqlError);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "CSqlDatabaseDocumentDelegateCompBase");
		qDebug() << "SQL-error" << sqlError.text();

		return false;
	}

	return true;
}

bool CSqlDatabaseDocumentDelegateCompBase::ClearDependentMetaInfo(const MetaFieldCleanupPlan& metaInfo) const
{
	if (!m_databaseEngineCompPtr.IsValid()){
		Q_ASSERT(false);
		return false;
	}

	if (metaInfo.objectIds.isEmpty()){
		return false;
	}

	QString tableName = GetTableName();

	QString jsonbExpr = QStringLiteral(R"("%1")").arg(s_dataMetaInfoColumn);

	for (const QString& metaInfoId : metaInfo.metaInfoIds){
		jsonbExpr = QStringLiteral("jsonb_set(%1, '{%2}', to_jsonb(''::text))")
			.arg(jsonbExpr, metaInfoId);
	}

	jsonbExpr = QStringLiteral("jsonb_set(%1, '{%2}', to_jsonb(''::text))")
		.arg(jsonbExpr, metaInfo.dependentKey);

	QString whereClause = QStringLiteral("%1 IN (%2)")
		.arg(CreateJsonExtractSql(s_dataMetaInfoColumn, metaInfo.dependentKey), SqlValueList(metaInfo.objectIds));

	QString schemaPrefix;
	if (m_tableSchemaAttrPtr.IsValid()){
		schemaPrefix = QStringLiteral("%1.").arg(*m_tableSchemaAttrPtr);
	}

	QString fullQuery = QStringLiteral(R"(UPDATE %1 "%2" SET "%3" = %4 WHERE %5;)")
		.arg(
				/*1*/ schemaPrefix,
				/*2*/ tableName,
				/*3*/ s_dataMetaInfoColumn,
				/*4*/ jsonbExpr,
				/*5*/ whereClause);

	QSqlError sqlError;
	m_databaseEngineCompPtr->ExecSqlQuery(fullQuery.toUtf8(), &sqlError);

	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "CSqlDatabaseDocumentDelegateCompBase");
		qDebug() << "SQL-error:" << sqlError.text();
		return false;
	}

	return true;
}


// protected methods

bool CSqlDatabaseDocumentDelegateCompBase::InsertTenantBindingBeforeDocument() const
{
	return false;
}


QVariantMap CSqlDatabaseDocumentDelegateCompBase::GetAdditionalInsertValues(const istd::IChangeable& /*object*/) const
{
	return QVariantMap();
}


QByteArray CSqlDatabaseDocumentDelegateCompBase::PrepareInsertNewObjectQuery(
			const QByteArray& typeId,
			const QByteArray& objectId,
			const QString& objectName,
			const QString& objectDescription,
			const istd::IChangeable& object,
			const imtbase::IOperationContext* operationContextPtr,
			const QVariant& revisionArgument) const
{
	QByteArray retVal;

	QByteArray documentContentJson;
	if (!WriteDataToMemory(typeId, object, documentContentJson)){
		SendCriticalMessage(0, QStringLiteral("Document data could not be written to the memory"), __FILE__);

		return retVal;
	}

	const quint32 checksum = istd::CCrcCalculator::GetCrcFromData((const quint8*)documentContentJson.constData(), imtbase::narrow_cast<int>(documentContentJson.size()));

	QString schemaPrefix;
	if (m_tableSchemaAttrPtr.IsValid()){
		schemaPrefix = QStringLiteral("%1.").arg(*m_tableSchemaAttrPtr);
	}

	// A write prepared against known revisions is written only if the document is still in that state:
	// - the new row takes the next revision number, which the revision index refuses if another revision was written in
	//   the meantime;
	// - only the expected current row is deactivated, and only in the expected state (Active, or Disabled for a deleted
	//   document), so the index of the active row refuses the new row if another row was activated;
	// - the new row takes its document ID from the row that this write deactivated. If the document was deleted or
	//   restored in the meantime, no row is deactivated, the document ID is NULL and the NOT NULL column refuses the row.
	QVariant effectiveRevisionArgument = revisionArgument;
	QString currentRowCondition;
	const QString escapedObjectId = EscapeSql(QString::fromUtf8(objectId));
	QString documentIdValue = QStringLiteral("'%1'").arg(escapedObjectId);
	const auto* revisionBasePtr = dynamic_cast<const imtbase::IUpdateRevisionBase*>(operationContextPtr);
	if (revisionBasePtr != nullptr){
		const imtbase::IUpdateRevisionBase::RevisionState revisionBase = revisionBasePtr->GetUpdateRevisionBase();
		if (revisionBase.IsValid()){
			const QString revisionExpression = CreateJsonExtractSql(s_revisionInfoColumn, s_revisionNumberKey, QMetaType::Int);

			effectiveRevisionArgument = QVariant(imtbase::narrow_cast<int>(revisionBase.lastRevision + 1));
			currentRowCondition = QStringLiteral(R"( AND %1 = %2 AND "%3" = '%4')")
						.arg(
							/*1*/ revisionExpression,
							/*2*/ QString::number(revisionBase.currentRevision),
							/*3*/ QString::fromUtf8(s_stateColumn),
							/*4*/ revisionBase.isCurrentActive ? QStringLiteral("Active") : QStringLiteral("Disabled"));
			documentIdValue = QStringLiteral(R"((SELECT "%1" FROM %2"%3" WHERE "%1" = '%4' AND %5 = %6 AND "%7" = 'InActive' LIMIT 1))")
						.arg(
							/*1*/ QString::fromUtf8(s_documentIdColumn),
							/*2*/ schemaPrefix,
							/*3*/ QString::fromUtf8(*m_tableNameAttrPtr),
							/*4*/ escapedObjectId,
							/*5*/ revisionExpression,
							/*6*/ QString::number(revisionBase.currentRevision),
							/*7*/ QString::fromUtf8(s_stateColumn));
		}
	}

	// Insert new entry into the document list table. Only the current row (Active or Disabled) is deactivated: the
	// rows of the history keep their state, and locking all of them made two concurrent writers of a document lock
	// them in different order and fail with a deadlock (PostgreSQL 40P01) instead of the conflict of the unique index.
	QString query = QStringLiteral(R"(UPDATE %1 "%2" SET "%3" = 'InActive' WHERE "%4" = '%5' AND "%3" <> 'InActive'%6;)")
					.arg(
						/*1*/ schemaPrefix,
						/*2*/ *m_tableNameAttrPtr,
						/*3*/ s_stateColumn,
						/*4*/ s_documentIdColumn,
						/*5*/ escapedObjectId,
						/*6*/ currentRowCondition
						);

	QByteArray metaInfoRepresentation;

	const bool useMetaData = m_useDataMetaInfoAttrPtr.IsValid() ? *m_useDataMetaInfoAttrPtr : false;
	if (useMetaData && m_metaInfoCreatorCompPtr.IsValid() && m_jsonBasedMetaInfoDelegateCompPtr.IsValid()){
		idoc::MetaInfoPtr metaInfoPtr;
		if (m_metaInfoCreatorCompPtr->CreateMetaInfo(&object, typeId, metaInfoPtr) && metaInfoPtr.IsValid()){
			if (!m_jsonBasedMetaInfoDelegateCompPtr->ToJsonRepresentation(*metaInfoPtr.GetPtr(), metaInfoRepresentation, typeId)){
				SendWarningMessage(0, QStringLiteral("Unable to create meta info representation for the object '%1' from the table '%2'").arg(objectId, GetTableName()));
			}
		}
	}

	QByteArray revisionInfoQuery;
	revisionInfoQuery = CreateRevisionInfoQuery(operationContextPtr, effectiveRevisionArgument, checksum);

	static const QString nullDataLiteral = QStringLiteral("NULL");

	QString columnsClause = QStringLiteral(R"("%1", "%2", "%3", "%4", "%5", "%6", "%7", "%8", "%9", "%10")")
				.arg(
						/*1*/  s_idColumn,
						/*2*/  s_typeIdColumn,
						/*3*/  s_documentIdColumn,
						/*4*/  s_nameColumn,
						/*5*/  s_descriptionColumn,
						/*6*/  s_documentColumn,
						/*7*/  s_dataMetaInfoColumn,
						/*8*/  s_revisionInfoColumn,
						/*9*/  s_lastModifiedColumn,
						/*10*/ s_stateColumn
					);

	QString valuesClause = QStringLiteral("'%1', '%2', %3, %4, %5, '%6', %7, %8, '%9', '%10'")
				.arg(
						/*1*/ QUuid::createUuid().toString(QUuid::WithoutBraces),
						/*2*/ EscapeSql(QString::fromUtf8(typeId)),
						/*3*/ documentIdValue,
						/*4*/ objectName.isEmpty() ? nullDataLiteral : SqlEncode(objectName).append('\'').prepend('\''),
						/*5*/ objectDescription.isEmpty() ? nullDataLiteral : SqlEncode(objectDescription).append('\'').prepend('\''),
						/*6*/ SqlEncode(documentContentJson),
						/*7*/ metaInfoRepresentation.isEmpty() ? nullDataLiteral : SqlEncode(metaInfoRepresentation).append('\'').prepend('\''),
						/*8*/ revisionInfoQuery.isEmpty() ? nullDataLiteral : revisionInfoQuery,
						/*9*/ QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs),
						/*10*/ QStringLiteral("Active")
					);

	const QVariantMap additionalValues = GetAdditionalInsertValues(object);
	for (auto it = additionalValues.cbegin(); it != additionalValues.cend(); ++it){
		columnsClause += ", " + imtdb::QuoteIdentifier(it.key());
		valuesClause += it.value().isNull() ? QStringLiteral(", NULL") : QStringLiteral(", '%1'").arg(SqlEncode(it.value().toString()));
	}

	query += QStringLiteral(R"(INSERT INTO %1 "%2"(%3) VALUES(%4);)")
				.arg(
					/*1*/ schemaPrefix,
					/*2*/ *m_tableNameAttrPtr,
					/*3*/ columnsClause,
					/*4*/ valuesClause
					);

	retVal = query.toUtf8();

	return retVal;
}


istd::IChangeableUniquePtr CSqlDatabaseDocumentDelegateCompBase::CreateObject(const QByteArray& typeId) const
{
	if (!m_typesCompPtr.IsValid()){
		return nullptr;
	}

	Q_ASSERT_X(m_documentFactoriesCompPtr.GetCount() == m_typesCompPtr->GetOptionsCount(), __FILE__, "Number of factories and resource types doesn't match");

	for (int i = 0; i < m_typesCompPtr->GetOptionsCount(); ++i){
		if (i < m_documentFactoriesCompPtr.GetCount()){
			if (typeId == m_typesCompPtr->GetOptionId(i)){
				return m_documentFactoriesCompPtr.CreateInstance(i);
			}
		}
	}

	return nullptr;
}


QByteArray CSqlDatabaseDocumentDelegateCompBase::CreateRevisionInfoQuery(
			const imtbase::IOperationContext* operationContextPtr,
			const QVariant& revisionArgument,
			quint32 checksum) const
{
	QVariantMap paramMap;
	paramMap[s_checksumKey] = QString::number(checksum);
	paramMap[s_revisionNumberKey] = revisionArgument;

	if (operationContextPtr != nullptr){
		imtbase::IOperationContext::IdentifableObjectInfo objectInfo = operationContextPtr->GetOperationOwnerId();
		paramMap[s_ownerIdKey] = objectInfo.id;
		paramMap[s_ownerNameKey] = objectInfo.name;

		const QByteArray json = imtbase::COperationChanges::ToJson(operationContextPtr, m_versionInfoCompPtr.GetPtr());

		paramMap[s_operationDescriptionKey] = SqlEncode(json);
	}

	QString revisionInfo = CreateJsonBuildObjectQuery(paramMap);

	return revisionInfo.toUtf8();
}


QByteArray CSqlDatabaseDocumentDelegateCompBase::CreateJsonBuildObjectQuery(const QVariantMap& paramMap) const
{
	const bool isSqlite = IsSQLite();
	QString revisionInfo = isSqlite
				? QStringLiteral(R"(json_object()")
				: QStringLiteral(R"(jsonb_build_object()");

	const QStringList keys = paramMap.keys();

	for (int i = 0; i < keys.size(); i++){
		if (i > 0){
			revisionInfo += QStringLiteral(", ");
		}

		QString key = keys[i];
		QVariant value = paramMap[key];

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
		const int typeId = value.typeId();
#else
		const int typeId = value.type();
#endif
		if (value.canConvert<RawSqlExpression>()){
			RawSqlExpression raw = value.value<RawSqlExpression>();
			revisionInfo += QStringLiteral("'%1', %2").arg(key, raw.sql);
		}
		else if (typeId == QMetaType::QString || typeId == QMetaType::QByteArray){
			revisionInfo += QStringLiteral("'%1', '%2'").arg(key, SqlEncode(value.toString()));
		}
		else if (typeId == QMetaType::Int){
			revisionInfo += QStringLiteral("'%1', %2").arg(key, QString::number(value.toInt()));
		}
		else if (typeId == QMetaType::Bool){
			revisionInfo += QStringLiteral("'%1', %2").arg(key, QString::number(value.toBool()));
		}
	}

	revisionInfo += ')';

	return revisionInfo.toUtf8();
}


QString CSqlDatabaseDocumentDelegateCompBase::CreateDocumentActionEntryQuery(
			const imtbase::IOperationContext* operationContextPtr,
			const QByteArray& documentId,
			imtdb::IDocumentActionJournal::EntryOperation operation) const
{
	if (CDocumentActionJournalQueries::GetDocumentActionId(operationContextPtr).isEmpty()){
		return QString();
	}

	const QByteArray tableSchema = m_tableSchemaAttrPtr.IsValid() ? *m_tableSchemaAttrPtr : QByteArray();

	return CDocumentActionJournalQueries::CreateDocumentEntryQuery(
				operationContextPtr,
				tableSchema,
				*m_tableNameAttrPtr,
				documentId,
				operation,
				CreateJsonExtractSql(s_revisionInfoColumn, s_revisionNumberKey, QMetaType::Int));
}


QString CSqlDatabaseDocumentDelegateCompBase::CreateUnrecordedDocumentActionEntryQuery(const imtbase::IOperationContext* operationContextPtr) const
{
	const QByteArray tableSchema = m_tableSchemaAttrPtr.IsValid() ? *m_tableSchemaAttrPtr : QByteArray();

	return CDocumentActionJournalQueries::CreateUnrecordedEntryQuery(operationContextPtr, tableSchema, *m_tableNameAttrPtr);
}


QString CSqlDatabaseDocumentDelegateCompBase::CreateJsonExtractSql(
			const QString& jsonName,
			const QString& key,
			QMetaType::Type metaType,
			const QString& tableAlias) const
{
	if (m_sqlJsonXPathExtractorCompPtr.IsValid()){
		return m_sqlJsonXPathExtractorCompPtr->ExtractXPath(jsonName, key, metaType, tableAlias);
	}

	return QString();
}


QString CSqlDatabaseDocumentDelegateCompBase::CreateTenantBindingTableName() const
{
	if (m_tableSchemaAttrPtr.IsValid() && !(*m_tableSchemaAttrPtr).isEmpty()){
		return QStringLiteral(R"(%1."TenantEntityBindings")").arg(*m_tableSchemaAttrPtr);
	}

	return QStringLiteral(R"("TenantEntityBindings")");
}


QByteArray CSqlDatabaseDocumentDelegateCompBase::CreateTenantBindingTableInitializationQuery() const
{
	return LoadTenantTableScript(QStringLiteral("CreateTenantEntityBindingsTable.sql"));
}


void CSqlDatabaseDocumentDelegateCompBase::EnsureTenantBindingTableExists() const
{
	if (m_tenantBindingTableInitialized){
		return;
	}

	if (!m_databaseEngineCompPtr.IsValid()){
		return;
	}

	QByteArray initQuery = CreateTenantBindingTableInitializationQuery();
	if (initQuery.isEmpty()){
		return;
	}

	QSqlError sqlError;
	m_databaseEngineCompPtr->ExecSqlQuery(initQuery, &sqlError);

	if (sqlError.type() != QSqlError::NoError){
		qWarning() << __FILE__ << __LINE__
					<< "\n\t| TenantEntityBindings table could not be initialized"
					<< "\n\t| Error: " << sqlError;
		return;
	}

	if (!AddColumnIfMissing(*m_databaseEngineCompPtr, CreateTenantBindingTableName(), QStringLiteral("TenantType"), QStringLiteral("INTEGER"), QStringLiteral("0"))){
		qWarning() << __FILE__ << __LINE__
					<< "\n\t| TenantType column could not be added to TenantEntityBindings";
		return;
	}

	m_tenantBindingTableInitialized = true;
}


void CSqlDatabaseDocumentDelegateCompBase::EnsureDocumentIndexes()
{
	if (!m_databaseEngineCompPtr.IsValid() || IsDuckDbDriver()){
		return;
	}

	const QString tableName = QString::fromUtf8(GetTableName());
	if (tableName.isEmpty() || !TableExists(tableName)){
		return;
	}

	DocumentTableIndexes::EnsureResult result;
	QString errorMessage;
	const bool isDone = DocumentTableIndexes::EnsureIndexes(
				*m_databaseEngineCompPtr, GetTableScheme(), tableName, IsSQLite(), result, errorMessage);

	if (result.deactivatedRows > 0){
		SendWarningMessage(0, QStringLiteral("Table '%1': %2 surplus current (Active or Disabled) revisions were set to InActive, the highest revision of each document stays current")
					.arg(tableName).arg(result.deactivatedRows));
	}

	if (result.removedRows > 0){
		SendWarningMessage(0, QStringLiteral("Table '%1': %2 rows with a revision number repeated within their document were removed")
					.arg(tableName).arg(result.removedRows));
	}

	if (!result.createdIndexes.isEmpty()){
		SendInfoMessage(0, QStringLiteral("Table '%1': created the indexes %2").arg(tableName, result.createdIndexes.join(QStringLiteral(", "))));
	}

	if (!isDone){
		SendErrorMessage(0, QStringLiteral("Table '%1': the unique indexes of the document revisions could not be created, concurrent changes of a document are not refused. Error: %2")
					.arg(tableName, errorMessage));
	}
}


bool CSqlDatabaseDocumentDelegateCompBase::EnsureDocumentShareTableExists() const
{
	if (!m_documentShareTableInitialized){
		m_documentShareTableInitialized = ExecuteTenantTableScript(QStringLiteral("CreateDocumentSharesTable.sql"));
	}

	return m_documentShareTableInitialized;
}


bool CSqlDatabaseDocumentDelegateCompBase::EnsureDocumentPublicationTableExists() const
{
	if (!m_documentPublicationTableInitialized){
		m_documentPublicationTableInitialized = ExecuteTenantTableScript(QStringLiteral("CreateDocumentPublicationsTable.sql"));
	}

	return m_documentPublicationTableInitialized;
}


bool CSqlDatabaseDocumentDelegateCompBase::ExecuteTenantTableScript(const QString& fileName) const
{
	const QByteArray script = LoadTenantTableScript(fileName);
	if (script.isEmpty()){
		return false;
	}

	// SQLite executes one statement per query, the Postgres script is a single DO block
	const QByteArrayList statements = IsSQLite() ? script.split(';') : QByteArrayList{script};
	for (const QByteArray& statement : statements){
		if (statement.trimmed().isEmpty()){
			continue;
		}

		QSqlError sqlError;
		m_databaseEngineCompPtr->ExecSqlQuery(statement, &sqlError);
		if (sqlError.type() != QSqlError::NoError){
			qWarning() << __FILE__ << __LINE__
						<< "\n\t|" << fileName << "could not be executed"
						<< "\n\t| Error: " << sqlError;
			return false;
		}
	}

	return true;
}


QString CSqlDatabaseDocumentDelegateCompBase::CreateTenantBindingFilterQuery(const QByteArray& tenantId, imtauth::TenantFilterMode filterMode) const
{
	bool useTenantBindings = m_useTenantEntityBindingsAttrPtr.IsValid() ? *m_useTenantEntityBindingsAttrPtr : true;
	if (!useTenantBindings){
		// Delegate is configured not to use TenantEntityBindings for ownership (e.g. Users).
		// No binding-based tenant scoping filter is applied for such collections (global view).
		return QString();
	}

	const QString bindingsTableName = CreateTenantBindingTableName();
	const QString escapedEntityType = SqlEncode(GetTableName());
	const QString entityIdExpression = GetDocumentIdTextExpression();

	QString bindingsLookup = QStringLiteral(R"(SELECT 1 FROM %1 tenantBindings WHERE tenantBindings."EntityType" = '%2' AND tenantBindings."EntityId" = %3)")
			.arg(
					bindingsTableName,
					escapedEntityType,
					entityIdExpression);

	if (!tenantId.isEmpty()){
		bindingsLookup += QStringLiteral(R"( AND tenantBindings."TenantId" = '%1')")
				.arg(SqlEncode(tenantId));

		if (filterMode == imtauth::TFM_EXCLUDE){
			return QStringLiteral("NOT EXISTS (%1)").arg(bindingsLookup);
		}

		return QStringLiteral("EXISTS (%1)").arg(bindingsLookup);
	}

	// NoOrganization mode: empty TenantId binding and missing binding are equivalent.
	// Keep only records that have no non-empty tenant binding.
	QString nonEmptyTenantBindingsLookup = bindingsLookup
			+ QStringLiteral(R"( AND COALESCE(tenantBindings."TenantId", '') <> '')");
	return QStringLiteral("NOT EXISTS (%1)").arg(nonEmptyTenantBindingsLookup);
}


QString CSqlDatabaseDocumentDelegateCompBase::CreatePersonalSpacesFilterQuery() const
{
	const QString organizationBindingsLookup = QStringLiteral(R"(SELECT 1 FROM %1 tenantBindings WHERE tenantBindings."EntityType" = '%2' AND tenantBindings."EntityId" = %3 AND tenantBindings."TenantType" = %4 AND COALESCE(tenantBindings."TenantId", '') <> '')")
				.arg(
							CreateTenantBindingTableName(),
							SqlEncode(GetTableName()),
							GetDocumentIdTextExpression(),
							QString::number(static_cast<int>(imtbase::TT_ORGANIZATION)));

	return QStringLiteral("NOT EXISTS (%1)").arg(organizationBindingsLookup);
}


QByteArray CSqlDatabaseDocumentDelegateCompBase::CreateTenantBindingInsertQuery(
			const QByteArray& tenantId,
			const QByteArray& entityId,
			const imtbase::IOperationContext* operationContextPtr) const
{
	bool useTenantBindings = m_useTenantEntityBindingsAttrPtr.IsValid() ? *m_useTenantEntityBindingsAttrPtr : true;
	if (!useTenantBindings){
		return QByteArray();
	}

	return CreateTenantBindingInsertQueryOfType(GetTableName(), tenantId, entityId, operationContextPtr);
}


QByteArray CSqlDatabaseDocumentDelegateCompBase::CreateTenantBindingInsertQueryOfType(
			const QByteArray& entityType,
			const QByteArray& tenantId,
			const QByteArray& entityId,
			const imtbase::IOperationContext* operationContextPtr) const
{
	if (entityType.isEmpty() || tenantId.isEmpty() || entityId.isEmpty()){
		return QByteArray();
	}

	QByteArray ownerId;
	imtbase::TenantType tenantType = imtbase::TT_ORGANIZATION;
	if (operationContextPtr != nullptr){
		ownerId = operationContextPtr->GetOperationOwnerId().id;
		tenantType = operationContextPtr->GetTenantType();
	}

	const QByteArray databaseDriverId = m_databaseEngineCompPtr.IsValid() ? m_databaseEngineCompPtr->GetDatabaseDriverId() : QByteArray();
	const bool isSqlite = databaseDriverId.compare(QByteArrayLiteral("QSQLITE"), Qt::CaseInsensitive) == 0;
	const QString conflictClause = isSqlite
			? QStringLiteral("INSERT OR IGNORE INTO")
			: QStringLiteral("INSERT INTO");
	const QString onConflictClause = isSqlite
			? QString()
			: QStringLiteral(R"( ON CONFLICT ("TenantId", "EntityType", "EntityId") DO NOTHING)");

	const QString query = QStringLiteral(R"(%1 %2 ("Id", "TenantId", "TenantType", "EntityType", "EntityId", "CreatedAt", "CreatedByUserId") VALUES ('%3', '%4', %5, '%6', '%7', '%8', %9)%10;)")
								.arg(
									/*1*/ conflictClause,
									/*2*/ CreateTenantBindingTableName(),
									/*3*/ QUuid::createUuid().toString(QUuid::WithoutBraces),
									/*4*/ SqlEncode(tenantId),
									/*5*/ QString::number(static_cast<int>(tenantType)),
									/*6*/ SqlEncode(QString::fromUtf8(entityType)),
									/*7*/ SqlEncode(entityId),
									/*8*/ QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs),
									/*9*/ ownerId.isEmpty() ? QStringLiteral("NULL") : QStringLiteral("'%1'").arg(SqlEncode(ownerId)),
									/*10*/ onConflictClause
								);

	EnsureTenantBindingTableExists();

	return query.toUtf8();
}


QByteArray CSqlDatabaseDocumentDelegateCompBase::CreateTenantBindingDeleteQuery(const QByteArrayList& entityIds) const
{
	bool useTenantBindings = m_useTenantEntityBindingsAttrPtr.IsValid() ? *m_useTenantEntityBindingsAttrPtr : true;
	if (!useTenantBindings){
		return QByteArray();
	}

	return CreateTenantBindingDeleteQueryOfType(GetTableName(), entityIds);
}


QByteArray CSqlDatabaseDocumentDelegateCompBase::CreateTenantBindingDeleteQueryOfType(const QByteArray& entityType, const QByteArrayList& entityIds) const
{
	if (entityType.isEmpty() || entityIds.isEmpty()){
		return QByteArray();
	}

	const QString query = QStringLiteral(R"(DELETE FROM %1 WHERE "EntityType" = '%2' AND "EntityId" IN (%3);)")
			.arg(
					CreateTenantBindingTableName(),
					SqlEncode(QString::fromUtf8(entityType)),
					SqlValueList(entityIds));

	return query.toUtf8();
}


QString CSqlDatabaseDocumentDelegateCompBase::CreateDocumentShareTableName() const
{
	if (m_tableSchemaAttrPtr.IsValid() && !(*m_tableSchemaAttrPtr).isEmpty()){
		return QStringLiteral(R"(%1."DocumentShares")").arg(*m_tableSchemaAttrPtr);
	}

	return QStringLiteral(R"("DocumentShares")");
}


QString CSqlDatabaseDocumentDelegateCompBase::CreateDocumentPublicationTableName() const
{
	if (m_tableSchemaAttrPtr.IsValid() && !(*m_tableSchemaAttrPtr).isEmpty()){
		return QStringLiteral(R"(%1."DocumentPublications")").arg(*m_tableSchemaAttrPtr);
	}

	return QStringLiteral(R"("DocumentPublications")");
}


QString CSqlDatabaseDocumentDelegateCompBase::CreateTenantFilterQuery(const imtauth::ITenantFilterParam& tenantFilter) const
{
	const QString spaceFilterQuery = CreateSpaceFilterQuery(tenantFilter);
	if (spaceFilterQuery.isEmpty()){
		return spaceFilterQuery;
	}

	const QString publicationFilterQuery = CreatePublicationFilterQuery(tenantFilter);
	if (publicationFilterQuery.isEmpty()){
		return spaceFilterQuery;
	}

	return QStringLiteral("(%1) OR (%2)").arg(spaceFilterQuery, publicationFilterQuery);
}


QString CSqlDatabaseDocumentDelegateCompBase::CreatePublicationFilterQuery(const imtauth::ITenantFilterParam& tenantFilter) const
{
	const bool useTenantBindings = m_useTenantEntityBindingsAttrPtr.IsValid() ? *m_useTenantEntityBindingsAttrPtr : true;
	const imtauth::SharingScope sharingScope = tenantFilter.GetSharingScope();
	if (		!useTenantBindings ||
				tenantFilter.GetFilterMode() == imtauth::TFM_EXCLUDE ||
				(sharingScope != imtauth::SS_ALL && sharingScope != imtauth::SS_ACCESSIBLE) ||
				!EnsureDocumentPublicationTableExists()){
		return QString();
	}

	QString retVal = QStringLiteral(R"(EXISTS (SELECT 1 FROM )") + CreateDocumentPublicationTableName() + QStringLiteral(" documentPublications")
				+ QStringLiteral(R"( WHERE documentPublications."EntityType" = ')") + SqlEncode(GetTableName())
				+ QStringLiteral(R"(' AND documentPublications."EntityId" = )") + GetDocumentIdTextExpression();

	// The owner access of a published document is its removal, see IDocumentPublication
	const imtauth::IDocumentShareInfo::AccessLevel accessLevel = tenantFilter.GetMinimumAccessLevel();
	if (accessLevel >= imtauth::IDocumentShareInfo::DAL_OWNER){
		retVal += QStringLiteral(R"( AND documentPublications."IsRemovable" = 1)");
	}
	else if (accessLevel == imtauth::IDocumentShareInfo::DAL_EDIT){
		retVal += QStringLiteral(R"( AND documentPublications."IsReadOnly" = 0)");
	}

	return retVal + ')';
}


QString CSqlDatabaseDocumentDelegateCompBase::CreateSpaceFilterQuery(const imtauth::ITenantFilterParam& tenantFilter) const
{
	const imtbase::TenantType tenantType = tenantFilter.GetTenantType();
	const imtauth::TenantFilterMode filterMode = tenantFilter.GetFilterMode();
	const bool useTenantBindings = m_useTenantEntityBindingsAttrPtr.IsValid() ? *m_useTenantEntityBindingsAttrPtr : true;

	// A collection without isolation has no personal spaces; an organization still reaches its own filter (e.g. the members of Users)
	const QByteArray tenantId = (tenantType == imtbase::TT_USER && !useTenantBindings) ? QByteArray() : tenantFilter.GetTenantId();

	if (useTenantBindings || !tenantId.isEmpty()){
		EnsureTenantBindingTableExists();
	}

	// Every personal space at once: the superuser outside of organizations
	if (useTenantBindings && tenantType == imtbase::TT_USER && tenantId.isEmpty()){
		return CreatePersonalSpacesFilterQuery();
	}

	const QString ownFilterQuery = CreateTenantBindingFilterQuery(tenantId, filterMode);

	// Documents are shared between organizations only
	if (!useTenantBindings || tenantId.isEmpty() || filterMode == imtauth::TFM_EXCLUDE){
		return ownFilterQuery;
	}

	const imtauth::SharingScope sharingScope = tenantFilter.GetSharingScope();

	QString accessibleFilterQuery;
	if (sharingScope == imtauth::SS_ACCESSIBLE){
		const QString foreignBindingsLookup = QStringLiteral(R"(SELECT 1 FROM )") + CreateTenantBindingTableName()
					+ QStringLiteral(R"( tenantBindings WHERE tenantBindings."EntityType" = ')") + SqlEncode(GetTableName())
					+ QStringLiteral(R"(' AND tenantBindings."EntityId" = )") + GetDocumentIdTextExpression()
					+ QStringLiteral(R"( AND COALESCE(tenantBindings."TenantId", '') <> '' AND tenantBindings."TenantId" <> ')") + SqlEncode(tenantId) + '\'';

		accessibleFilterQuery = QStringLiteral("(%1) OR NOT EXISTS (%2)").arg(ownFilterQuery, foreignBindingsLookup);
	}

	// A user receives no documents; it gives the ones of its personal space under contracts with people
	if (tenantType == imtbase::TT_USER){
		switch (sharingScope){
		case imtauth::SS_ACCESSIBLE:
			return accessibleFilterQuery;
		case imtauth::SS_INCOMING:
			return QStringLiteral("1 = 0");
		case imtauth::SS_OUTGOING:
			return EnsureDocumentShareTableExists()
						? QStringLiteral("(%1) AND (%2)").arg(ownFilterQuery, CreateOutgoingShareFilterQuery(tenantId))
						: QStringLiteral("1 = 0");
		case imtauth::SS_OWN:
		case imtauth::SS_ALL:
			break;
		}

		return ownFilterQuery;
	}

	if (sharingScope != imtauth::SS_OWN && !EnsureDocumentShareTableExists()){
		switch (sharingScope){
		case imtauth::SS_ALL:
			return ownFilterQuery;
		case imtauth::SS_ACCESSIBLE:
			return accessibleFilterQuery;
		default:
			return QStringLiteral("1 = 0");
		}
	}

	switch (sharingScope){
	case imtauth::SS_ACCESSIBLE:
		return QStringLiteral("(%1) OR (%2)").arg(accessibleFilterQuery, CreateIncomingShareFilterQuery(tenantFilter));
	case imtauth::SS_ALL:
		return QStringLiteral("(%1) OR (%2)").arg(ownFilterQuery, CreateIncomingShareFilterQuery(tenantFilter));
	case imtauth::SS_INCOMING:
		return CreateIncomingShareFilterQuery(tenantFilter);
	case imtauth::SS_OUTGOING:
		return QStringLiteral("(%1) AND (%2)").arg(ownFilterQuery, CreateOutgoingShareFilterQuery(tenantId));
	case imtauth::SS_OWN:
		break;
	}

	return ownFilterQuery;
}


QString CSqlDatabaseDocumentDelegateCompBase::CreateIncomingShareFilterQuery(const imtauth::ITenantFilterParam& tenantFilter) const
{
	return QStringLiteral(R"(EXISTS (SELECT 1 FROM )") + CreateDocumentShareTableName() + QStringLiteral(R"( documentShares)")
				+ QStringLiteral(R"( WHERE documentShares."EntityId" = )") + GetDocumentIdTextExpression()
				+ QStringLiteral(" AND ") + CreateIncomingShareConditions(tenantFilter) + ')';
}


QString CSqlDatabaseDocumentDelegateCompBase::CreateIncomingShareConditions(const imtauth::ITenantFilterParam& tenantFilter) const
{
	const QString currentTime = IsSQLite()
				? QStringLiteral("strftime('%Y-%m-%dT%H:%M:%fZ', 'now')")
				: QStringLiteral("(NOW() AT TIME ZONE 'UTC')");

	QString retVal = QStringLiteral(R"(documentShares."TargetTenantId" = ')") + SqlEncode(tenantFilter.GetTenantId())
				+ QStringLiteral(R"(' AND documentShares."Status" = )") + QString::number(imtauth::IDocumentShareInfo::DSS_ACTIVE)
				+ QStringLiteral(R"( AND documentShares."AccessLevel" >= )") + QString::number(tenantFilter.GetMinimumAccessLevel())
				+ QStringLiteral(R"( AND (documentShares."ValidUntil" IS NULL OR documentShares."ValidUntil" > )") + currentTime + ')';

	// A share works while its owner holds the document: one left by a move gives no access.
	// The owner is an organization, or a user giving a document of its personal space under a contract with people
	const bool useTenantBindings = m_useTenantEntityBindingsAttrPtr.IsValid() ? *m_useTenantEntityBindingsAttrPtr : true;
	auto ownerBinding = [this](imtbase::TenantType tenantType){
		return QStringLiteral(R"(EXISTS (SELECT 1 FROM %1 shareOwnerBindings WHERE shareOwnerBindings."EntityType" = '%2' AND shareOwnerBindings."EntityId" = documentShares."EntityId" AND shareOwnerBindings."TenantId" = documentShares."OwnerTenantId" AND shareOwnerBindings."TenantType" = %3))")
					.arg(
								CreateTenantBindingTableName(),
								SqlEncode(GetTableName()),
								QString::number(static_cast<int>(tenantType)));
	};

	const QString organizationOwned = useTenantBindings ? ownerBinding(imtbase::TT_ORGANIZATION) : QString();
	const QString userOwned = useTenantBindings ? ownerBinding(imtbase::TT_USER) : QString();
	const QString userOwnerKey = QStringLiteral("'") + SqlEncode(imtauth::s_userShareOwner) + QStringLiteral(R"(/' || documentShares."ContractId")");

	// Who of the organization sees a received document is its own decision: every member, some groups, or the distributors only
	if (tenantFilter.IsGroupRestrictionEnabled()){
		QStringList groupConditions;
		for (const QByteArray& groupId : tenantFilter.GetUserGroupIds()){
			groupConditions << QStringLiteral(R"(documentShares."TargetGroupIds" LIKE '%,)") + SqlEncode(groupId) + QStringLiteral(",%'");
		}

		QStringList distributionConditions;
		distributionConditions << QStringLiteral(R"(documentShares."DistributionMode" = %1)").arg(QString::number(imtauth::IDocumentShareInfo::DDM_ALL_MEMBERS));
		if (!groupConditions.isEmpty()){
			distributionConditions << QStringLiteral(R"((documentShares."DistributionMode" = %1 AND (%2)))")
						.arg(QString::number(imtauth::IDocumentShareInfo::DDM_GROUPS), groupConditions.join(QStringLiteral(" OR ")));
		}

		if (tenantFilter.IsShareDistributor()){
			distributionConditions << QStringLiteral(R"(documentShares."DistributionMode" = %1)").arg(QString::number(imtauth::IDocumentShareInfo::DDM_UNDISTRIBUTED));
		}

		// A share following the decision of the organization for its contract: the contracts whose decision lets the user see it
		QStringList defaultKeys;
		for (const QByteArray& shareKey : tenantFilter.GetDefaultDistributedShareKeys()){
			defaultKeys << '\'' + SqlEncode(shareKey) + '\'';
		}

		if (!defaultKeys.isEmpty()){
			distributionConditions << QStringLiteral(R"((documentShares."DistributionMode" = %1 AND documentShares."OwnerTenantId" || '/' || documentShares."ContractId" IN (%2)))")
						.arg(QString::number(imtauth::IDocumentShareInfo::DDM_CONTRACT_DEFAULT), defaultKeys.join(QStringLiteral(", ")));

			// The documents of the users follow the decision for their contract with people, whoever gave them
			if (useTenantBindings){
				distributionConditions << QStringLiteral(R"((documentShares."DistributionMode" = %1 AND %2 IN (%3)))")
							.arg(QString::number(imtauth::IDocumentShareInfo::DDM_CONTRACT_DEFAULT), userOwnerKey, defaultKeys.join(QStringLiteral(", ")));
			}
		}

		retVal += QStringLiteral(" AND (") + distributionConditions.join(QStringLiteral(" OR ")) + ')';
	}

	// A share gives access while the link of the two in its contract is in force and allows to share
	if (tenantFilter.IsShareKeyRestrictionEnabled()){
		QStringList shareKeys;
		for (const QByteArray& shareKey : tenantFilter.GetEffectiveShareKeys()){
			shareKeys << '\'' + SqlEncode(shareKey) + '\'';
		}

		if (shareKeys.isEmpty()){
			retVal += QStringLiteral(" AND 1 = 0");
		}
		else{
			const QString keyList = shareKeys.join(QStringLiteral(", "));
			const QString organizationShare = QStringLiteral(R"(documentShares."OwnerTenantId" || '/' || documentShares."ContractId" IN ()") + keyList + ')';
			retVal += useTenantBindings
						? QStringLiteral(" AND ((%1 AND %2) OR (%3 AND %4 IN (%5)))").arg(organizationOwned, organizationShare, userOwned, userOwnerKey, keyList)
						: QStringLiteral(" AND ") + organizationShare;
		}

		return retVal;
	}

	// Without the keys only the documents of organizations: a personal document is never shared without its contract
	if (useTenantBindings){
		retVal += QStringLiteral(" AND ") + organizationOwned;
	}

	if (tenantFilter.IsShareOwnerRestrictionEnabled()){
		QStringList ownerIds;
		for (const QByteArray& ownerTenantId : tenantFilter.GetShareOwnerTenantIds()){
			ownerIds << '\'' + SqlEncode(ownerTenantId) + '\'';
		}

		retVal += ownerIds.isEmpty()
					? QStringLiteral(" AND 1 = 0")
					: QStringLiteral(R"( AND documentShares."OwnerTenantId" IN ()") + ownerIds.join(QStringLiteral(", ")) + ')';
	}

	return retVal;
}


QString CSqlDatabaseDocumentDelegateCompBase::CreateReceivedDocumentFilterQuery(const iprm::IParamsSet& filterParams) const
{
	iprm::TParamsPtr<imtauth::ITenantFilterParam> tenantFilterPtr(&filterParams, "TenantFilter", false);
	if (!tenantFilterPtr.IsValid()){
		return QString();
	}

	const bool useTenantBindings = m_useTenantEntityBindingsAttrPtr.IsValid() ? *m_useTenantEntityBindingsAttrPtr : true;
	if (		!useTenantBindings ||
				tenantFilterPtr->GetTenantType() != imtbase::TT_ORGANIZATION ||
				tenantFilterPtr->GetTenantId().isEmpty() ||
				tenantFilterPtr->GetFilterMode() == imtauth::TFM_EXCLUDE ||
				tenantFilterPtr->GetSharingScope() == imtauth::SS_OWN ||
				tenantFilterPtr->GetSharingScope() == imtauth::SS_OUTGOING ||
				!EnsureDocumentShareTableExists()){
		return QString();
	}

	return CreateIncomingShareFilterQuery(*tenantFilterPtr);
}


QString CSqlDatabaseDocumentDelegateCompBase::CreateOutgoingShareFilterQuery(const QByteArray& tenantId) const
{
	return QStringLiteral(R"(EXISTS (SELECT 1 FROM )") + CreateDocumentShareTableName() + QStringLiteral(R"( documentShares)")
				+ QStringLiteral(R"( WHERE documentShares."EntityId" = )") + GetDocumentIdTextExpression()
				+ QStringLiteral(R"( AND documentShares."OwnerTenantId" = ')") + SqlEncode(tenantId) + QStringLiteral("')");
}


QString CSqlDatabaseDocumentDelegateCompBase::CreateContractFilterQuery(const imtauth::IContractDocumentFilter& contractFilter, const imtauth::ITenantFilterParam* tenantFilterPtr) const
{
	const imtauth::IContractDocumentFilter::FilterMode mode = contractFilter.GetFilterMode();
	const bool isWithout = mode == imtauth::IContractDocumentFilter::FM_WITHOUT_CONTRACT;

	// Without the shares no document is shared under a contract
	if (!EnsureDocumentShareTableExists()){
		return isWithout ? QString() : QStringLiteral("1 = 0");
	}

	QString condition = QStringLiteral(R"(documentShares."EntityId" = )") + GetDocumentIdTextExpression()
				+ QStringLiteral(R"( AND COALESCE(documentShares."ContractId", '') <> '')");

	if (mode == imtauth::IContractDocumentFilter::FM_ANY){
		QStringList contractIds;
		for (const QByteArray& contractId : contractFilter.GetContractIds()){
			contractIds << '\'' + SqlEncode(contractId) + '\'';
		}

		if (contractIds.isEmpty()){
			return QStringLiteral("1 = 0");
		}

		condition += QStringLiteral(R"( AND documentShares."ContractId" IN ()") + contractIds.join(QStringLiteral(", ")) + ')';
	}

	// The shares of the organization: given by it, also under a contract that ended, or given to it and giving its user access now.
	// The contract and the access are checked on the same share: a document seen through one contract is not listed under another
	if (tenantFilterPtr != nullptr && !tenantFilterPtr->GetTenantId().isEmpty()){
		condition += QStringLiteral(R"( AND (documentShares."OwnerTenantId" = '%1' OR (%2)))")
					.arg(SqlEncode(tenantFilterPtr->GetTenantId()), CreateIncomingShareConditions(*tenantFilterPtr));
	}

	const QString lookup = QStringLiteral(R"(SELECT 1 FROM )") + CreateDocumentShareTableName() + QStringLiteral(" documentShares WHERE ") + condition;

	return (isWithout ? QStringLiteral("NOT EXISTS (%1)") : QStringLiteral("EXISTS (%1)")).arg(lookup);
}


QByteArray CSqlDatabaseDocumentDelegateCompBase::CreateDocumentShareDeleteQuery(const QString& entityIdSelection) const
{
	const bool useTenantBindings = m_useTenantEntityBindingsAttrPtr.IsValid() ? *m_useTenantEntityBindingsAttrPtr : true;
	if (!useTenantBindings || entityIdSelection.isEmpty() || !EnsureDocumentShareTableExists()){
		return QByteArray();
	}

	return (QStringLiteral(R"(DELETE FROM )") + CreateDocumentShareTableName()
				+ QStringLiteral(R"( WHERE "EntityId" IN ()") + entityIdSelection + QStringLiteral(");")).toUtf8();
}


QByteArray CSqlDatabaseDocumentDelegateCompBase::CreateDocumentPublicationDeleteQuery(const QString& entityIdSelection) const
{
	const bool useTenantBindings = m_useTenantEntityBindingsAttrPtr.IsValid() ? *m_useTenantEntityBindingsAttrPtr : true;
	if (!useTenantBindings || entityIdSelection.isEmpty() || !EnsureDocumentPublicationTableExists()){
		return QByteArray();
	}

	return (QStringLiteral(R"(DELETE FROM )") + CreateDocumentPublicationTableName()
				+ QStringLiteral(R"( WHERE "EntityType" = ')") + SqlEncode(GetTableName())
				+ QStringLiteral(R"(' AND "EntityId" IN ()") + entityIdSelection + QStringLiteral(");")).toUtf8();
}


// reimplemented (imtdb::CSqlDatabaseObjectDelegateCompBase)

QString CSqlDatabaseDocumentDelegateCompBase::GetBaseSelectionQuery() const
{
	QString schema;
	if (m_tableSchemaAttrPtr.IsValid()){
		schema = *m_tableSchemaAttrPtr + '.';
	}

	Q_ASSERT(!(*m_tableNameAttrPtr).isEmpty());

	QString tableName = *m_tableNameAttrPtr;
	QByteArray joinTablesQuery = CreateJoinTablesQuery();

	QString customColumns = GetCustomColumnsQuery();
	if (!customColumns.isEmpty()){
		customColumns = QStringLiteral(", ") + customColumns;
	}

	const QString tagsColumn = CreateTagsColumnQuery(IsSQLite() ? QStringLiteral(R"(root."DocumentId")") : QStringLiteral(R"(root."DocumentId"::text)"));
	if (!tagsColumn.isEmpty()){
		customColumns += QStringLiteral(", ") + tagsColumn;
	}

	if (IsSQLite()){
		QString query = QStringLiteral(R"(
							SELECT
								root.*,
								root1."TimeStamp" AS "Added" %4
							FROM %1"%2" AS root
							LEFT JOIN (
								SELECT root1."DocumentId", root1."TimeStamp"
								FROM %1"%2" AS root1
								WHERE root1."RevisionInfo" IS NOT NULL
								  AND CAST(json_extract(root1."RevisionInfo", '$.RevisionNumber') AS INTEGER) = 1
							) AS root1
							ON root1."DocumentId" = root."DocumentId"
							%3)")
						.arg(
							/*1*/ schema,
							/*2*/ tableName,
								/*3*/ joinTablesQuery.isEmpty() ? QString() : joinTablesQuery,
							/*4*/ customColumns
						);

		return query;
	}

	QString query = QStringLiteral(R"(
			SELECT
				root.*,
				root1."%6" as "%7" %5
			FROM %2"%3" as root
			-- No LIMIT on the derived table: revision 1 is already one row per document, and
			-- limiting it to a single row left every other document with a NULL "Added".
			LEFT JOIN (
				SELECT
					"%8", "%6", "%9"
				FROM %2"%3"
				WHERE %1 = 1
			) AS root1 ON root1."%8" = root."%8"
			%4)")
					.arg(
						/*1*/ CreateJsonExtractSql(s_revisionInfoColumn, s_revisionNumberKey, QMetaType::Int),
						/*2*/ schema,
						/*3*/ tableName,
						/*4*/ joinTablesQuery.isEmpty() ? QString() : joinTablesQuery,
						/*5*/ customColumns,
						/*6*/ s_lastModifiedColumn,
						/*7*/ s_addedColumn,
						/*8*/ s_documentIdColumn,
						/*9*/ s_revisionInfoColumn
					);

	return query;
}


idoc::MetaInfoPtr CSqlDatabaseDocumentDelegateCompBase::CreateObjectMetaInfo(const QByteArray& typeId) const
{
	if (m_metaInfoCreatorCompPtr.IsValid()){
		QByteArrayList supportedTypeIds = m_metaInfoCreatorCompPtr->GetSupportedTypeIds();
		if (!supportedTypeIds.contains(typeId)){
			Q_ASSERT(false);

			return idoc::MetaInfoPtr();
		}

		idoc::MetaInfoPtr metaInfoPtr;
		if (m_metaInfoCreatorCompPtr->CreateMetaInfo(nullptr, typeId, metaInfoPtr)){
			Q_ASSERT(metaInfoPtr.IsValid());

			return metaInfoPtr;
		}

		Q_ASSERT(false);

		return idoc::MetaInfoPtr();
	}

	return idoc::MetaInfoPtr(new imod::TModelWrap<idoc::CStandardDocumentMetaInfo>);
}


bool CSqlDatabaseDocumentDelegateCompBase::SetObjectMetaInfoFromRecord(
			const QSqlRecord& record,
			idoc::IDocumentMetaInfo& metaInfo) const
{
	if (!record.contains(s_dataMetaInfoColumn)){
		return true;
	}

	if (!m_jsonBasedMetaInfoDelegateCompPtr.IsValid()){
		return true;
	}

	const QByteArray metaInfoRepresentation = record.value(s_dataMetaInfoColumn).toByteArray();
	if (metaInfoRepresentation.isEmpty()){
		return true;
	}

	const QByteArray typeId = imtdb::VariantToByteArray(record.value(s_typeIdColumn));

	return m_jsonBasedMetaInfoDelegateCompPtr->FromJsonRepresentation(
				metaInfoRepresentation,
				metaInfo,
				typeId
				);
}


bool CSqlDatabaseDocumentDelegateCompBase::CreatePaginationQuery(int offset, int count, QByteArray& paginationQuery) const
{
	paginationQuery.clear();

	if (offset >= 0 && count > 0){
		if (IsSQLite()){
			paginationQuery = QStringLiteral("LIMIT %1 OFFSET %2").arg(QString::number(count), QString::number(offset)).toUtf8();
		}
		else{
			paginationQuery = QStringLiteral("OFFSET %1 ROWS FETCH NEXT %2 ROWS ONLY").arg(QString::number(offset), QString::number(count)).toUtf8();
		}
	}

	return true;
}


bool CSqlDatabaseDocumentDelegateCompBase::CreateSortQuery(const imtbase::IComplexCollectionFilter& collectionFilter, QString& sortQuery) const
{
	bool retVal = BaseClass::CreateSortQuery(collectionFilter, sortQuery);

	if (!sortQuery.isEmpty()) {
		SubstituteFieldIds(sortQuery, false);
	}

	return retVal;
}


bool CSqlDatabaseDocumentDelegateCompBase::CreateTableFilterConditions(const iprm::IParamsSet& filterParams, QStringList& conditions) const
{
	// A parameter of another type is refused: without its condition the selection would take more documents.
	if (imtbase::HasParameterOfAnotherType<imtcol::IObjectTypeIdFilter>(filterParams, QByteArrayLiteral("ObjectTypeIdFilter"))
				|| imtbase::HasParameterOfAnotherType<imtcol::IDocumentIdFilter>(filterParams, QByteArrayLiteral("DocumentIdFilter"))
				|| imtbase::HasParameterOfAnotherType<imtcol::IDocumentCollectionFilter>(filterParams, QByteArrayLiteral("DocumentFilter"))
				|| imtbase::HasParameterOfAnotherType<imtcol::IDocumentCollectionFilter>(filterParams, imtcol::IDocumentCollectionFilter::SET_OPERATION_PARAM_ID)
				|| imtbase::HasParameterOfAnotherType<imtauth::ITenantFilterParam>(filterParams, QByteArrayLiteral("TenantFilter"))
				|| imtbase::HasParameterOfAnotherType<imtauth::IContractDocumentFilter>(filterParams, QByteArrayLiteral("ContractFilter")))
	{
		return false;
	}

	iprm::TParamsPtr<imtcol::IObjectTypeIdFilter> objectTypeIdFilterPtr(&filterParams, QByteArrayLiteral("ObjectTypeIdFilter"), false);
	if (objectTypeIdFilterPtr.IsValid() && !objectTypeIdFilterPtr->GetObjectTypeId().isEmpty()){
		conditions << QStringLiteral(R"("%1" = '%2')").arg(s_typeIdColumn, SqlEncode(objectTypeIdFilterPtr->GetObjectTypeId()));
	}

	iprm::TParamsPtr<imtcol::IDocumentIdFilter> documentIdFilterPtr(&filterParams, QByteArrayLiteral("DocumentIdFilter"), false);
	if (documentIdFilterPtr.IsValid()){
		QString documentIdFilterQuery;
		if (!CreateDocumentIdFilterQuery(*documentIdFilterPtr, documentIdFilterQuery)){
			return false;
		}

		conditions << documentIdFilterQuery;
	}

	// Without a document filter only the active documents are selected
	QString documentFilterQuery;
	iprm::TParamsPtr<imtcol::IDocumentCollectionFilter> documentFilterParamPtr(&filterParams, QByteArrayLiteral("DocumentFilter"), false);
	iprm::TParamsPtr<imtcol::IDocumentCollectionFilter> setOperationFilterPtr(&filterParams, imtcol::IDocumentCollectionFilter::SET_OPERATION_PARAM_ID, false);
	if (setOperationFilterPtr.IsValid()){
		const imtcol::IDocumentCollectionFilter::DocumentStates operationStates = setOperationFilterPtr->GetDocumentStates();
		if (operationStates.count() != 1){
			return false;
		}

		// A set operation takes the documents of its state; a document filter gives the document only.
		imtcol::CDocumentCollectionFilter operationFilter;
		operationFilter.AddDocumentState(operationStates.first());
		if (documentFilterParamPtr.IsValid()){
			operationFilter.SetDocumentId(documentFilterParamPtr->GetDocumentId());
		}

		if (!CreateDocumentCollectionFilterQuery(operationFilter, documentFilterQuery)){
			return false;
		}
	}
	else if (!documentFilterParamPtr.IsValid() || !CreateDocumentCollectionFilterQuery(*documentFilterParamPtr, documentFilterQuery)){
		documentFilterQuery = QStringLiteral(R"(root."%1" = 'Active')").arg(s_stateColumn);
	}

	conditions << documentFilterQuery;

	iprm::TParamsPtr<imtauth::ITenantFilterParam> tenantFilterPtr(&filterParams, QByteArrayLiteral("TenantFilter"), false);
	if (tenantFilterPtr.IsValid()){
		conditions << CreateTenantFilterQuery(*tenantFilterPtr);
	}

	iprm::TParamsPtr<imtauth::IContractDocumentFilter> contractFilterPtr(&filterParams, QByteArrayLiteral("ContractFilter"), false);
	if (contractFilterPtr.IsValid()){
		conditions << CreateContractFilterQuery(*contractFilterPtr, tenantFilterPtr.IsValid() ? tenantFilterPtr.GetPtr() : nullptr);
	}

	return true;
}


bool CSqlDatabaseDocumentDelegateCompBase::CreateFilterQuery(const iprm::IParamsSet& filterParams, QString& filterQuery) const
{
	if (!BaseClass::CreateFilterQuery(filterParams, filterQuery)){
		return false;
	}

	/**
		A set operation takes the documents that its parameters select within its scope: the documents of its state that
		the access filters of the server, the tenant and the contract filter, let through. Parameters that select nothing
		beyond the scope, whose filter is the filter of the scope, make no selection. The access filters alone stand for
		all documents they let through.
	*/
	if (filterParams.GetParameter(imtcol::IDocumentCollectionFilter::SET_OPERATION_PARAM_ID) == nullptr){
		return true;
	}

	const QByteArrayList scopeParamIds = {
				imtcol::IDocumentCollectionFilter::SET_OPERATION_PARAM_ID,
				QByteArrayLiteral("TenantFilter"),
				QByteArrayLiteral("ContractFilter")};

	iprm::IParamsSet::Ids clientParamIds = filterParams.GetParamIds();
	iprm::CParamsSet scopeParams;
	for (const QByteArray& scopeParamId : scopeParamIds){
		clientParamIds.remove(scopeParamId);

		const iser::ISerializable* scopeParamPtr = filterParams.GetParameter(scopeParamId);
		if (scopeParamPtr == nullptr){
			continue;
		}

		iser::ISerializableUniquePtr scopeParamCopyPtr;
		if (!scopeParamCopyPtr.MoveCastedPtr(scopeParamPtr->CloneMe())){
			return false;
		}

		scopeParams.SetEditableParameter(scopeParamId, scopeParamCopyPtr);
	}

	if (clientParamIds.isEmpty()){
		return true;
	}

	QString scopeFilterQuery;

	return BaseClass::CreateFilterQuery(scopeParams, scopeFilterQuery) && filterQuery != scopeFilterQuery;
}


bool CSqlDatabaseDocumentDelegateCompBase::CreateObjectIdFilterQuery(
			const imtcol::IObjectIdFilter& objectIdFilter,
			QString& objectIdFilterQuery,
			const QString& objectIdExpression) const
{
	// The ID of a document is in the column DocumentId, the column Id holds the ID of a revision.
	const QString documentIdExpression = objectIdExpression.isEmpty() ?
				QStringLiteral(R"(root."%1")").arg(s_documentIdColumn) :
				objectIdExpression;

	return BaseClass::CreateObjectIdFilterQuery(
				objectIdFilter,
				objectIdFilterQuery,
				documentIdExpression
	);
}


bool CSqlDatabaseDocumentDelegateCompBase::CreateDocumentSetSelection(
			const iprm::IParamsSet& selectionParams,
			imtcol::IDocumentCollectionFilter::DocumentState documentState,
			QString& idSelectionQuery) const
{
	idSelectionQuery.clear();

	// Empty parameters stand for no documents
	iprm::IParamsSet::Ids paramIds = selectionParams.GetParamIds();
	paramIds.remove(imtcol::IDocumentCollectionFilter::SET_OPERATION_PARAM_ID);
	if (paramIds.isEmpty()){
		return false;
	}

	imtcol::CDocumentCollectionFilter setOperationFilter;
	setOperationFilter.AddDocumentState(documentState);

	iprm::CParamsSet operationParams;
	operationParams.SetSlaveSet(&selectionParams);
	operationParams.SetEditableParameter(imtcol::IDocumentCollectionFilter::SET_OPERATION_PARAM_ID, &setOperationFilter);

	return CreateObjectSetSelection(operationParams, s_documentIdColumn, idSelectionQuery);
}


bool CSqlDatabaseDocumentDelegateCompBase::CreateTimeFilterQuery(const imtbase::ITimeFilterParam& timeFilter, QString& timeFilterQuery, const QString& timeFieldId) const
{
	if (IsSQLite()){
		QString addedStrQuery = QStringLiteral(R"((SELECT "TimeStamp" FROM "%1" as temp WHERE %2 = 1 AND root."DocumentId" = temp."DocumentId" LIMIT 1))")
		.arg(
			*m_tableNameAttrPtr,
			CreateJsonExtractSql(QStringLiteral("RevisionInfo"), QStringLiteral("RevisionNumber"), QMetaType::Int)
			);

		switch (timeFilter.GetTimeUnit()){
		case imtbase::ITimeFilterParam::TU_CUSTOM:
			break;
		case imtbase::ITimeFilterParam::TU_HOUR:
			switch (timeFilter.GetInterpretationMode()){
			case imtbase::ITimeFilterParam::IM_CURRENT:
				timeFilterQuery += QStringLiteral(R"((strftime('%Y-%m-%d %H', %1) = strftime('%Y-%m-%d %H', 'now')))").arg(addedStrQuery);
				break;
			case imtbase::ITimeFilterParam::IM_LAST:
				timeFilterQuery += QStringLiteral(R"((strftime('%Y-%m-%d %H', %1) = strftime('%Y-%m-%d %H', datetime('now', '-1 hour'))))").arg(addedStrQuery);
				break;
			case imtbase::ITimeFilterParam::IM_FOR:
				timeFilterQuery += QStringLiteral(R"((%1 >= datetime('now', '-1 hour') AND %1 <= datetime('now')))").arg(addedStrQuery);
				break;
			}
			break;
		case imtbase::ITimeFilterParam::TU_DAY:
			switch (timeFilter.GetInterpretationMode()){
			case imtbase::ITimeFilterParam::IM_CURRENT:
				timeFilterQuery += QStringLiteral(R"((date(%1) = date('now')))").arg(addedStrQuery);
				break;
			case imtbase::ITimeFilterParam::IM_LAST:
				timeFilterQuery += QStringLiteral(R"((date(%1) = date('now', '-1 day')))").arg(addedStrQuery);
				break;
			case imtbase::ITimeFilterParam::IM_FOR:
				timeFilterQuery += QStringLiteral(R"((%1 >= datetime('now', '-1 day') AND %1 <= datetime('now')))").arg(addedStrQuery);
				break;
			}
			break;
		case imtbase::ITimeFilterParam::TU_WEEK:
			switch (timeFilter.GetInterpretationMode()){
			case imtbase::ITimeFilterParam::IM_CURRENT:
				timeFilterQuery += QStringLiteral(R"(strftime('%Y-%W', %1) = strftime('%Y-%W', 'now'))").arg(addedStrQuery);
				break;
			case imtbase::ITimeFilterParam::IM_LAST:
				timeFilterQuery += QStringLiteral(R"(strftime('%Y-%W', %1) = strftime('%Y-%W', datetime('now', '-7 days')))").arg(addedStrQuery);
				break;
			case imtbase::ITimeFilterParam::IM_FOR:
				timeFilterQuery += QStringLiteral(R"((%1 >= datetime('now', '-7 days') AND %1 <= datetime('now')))").arg(addedStrQuery);
				break;
			}
			break;
		case imtbase::ITimeFilterParam::TU_MONTH:
			switch (timeFilter.GetInterpretationMode()){
			case imtbase::ITimeFilterParam::IM_CURRENT:
				timeFilterQuery += QStringLiteral(R"(strftime('%Y-%m', %1) = strftime('%Y-%m', 'now'))").arg(addedStrQuery);
				break;
			case imtbase::ITimeFilterParam::IM_LAST:
				timeFilterQuery += QStringLiteral(R"(strftime('%Y-%m', %1) = strftime('%Y-%m', datetime('now', '-1 month')))").arg(addedStrQuery);
				break;
			case imtbase::ITimeFilterParam::IM_FOR:
				timeFilterQuery += QStringLiteral(R"((%1 >= datetime('now', '-1 month') AND %1 <= datetime('now')))").arg(addedStrQuery);
				break;
			}
			break;
		case imtbase::ITimeFilterParam::TU_YEAR:
			switch (timeFilter.GetInterpretationMode()){
			case imtbase::ITimeFilterParam::IM_CURRENT:
				timeFilterQuery += QStringLiteral(R"(strftime('%Y', %1) = strftime('%Y', 'now'))").arg(addedStrQuery);
				break;
			case imtbase::ITimeFilterParam::IM_LAST:
				timeFilterQuery += QStringLiteral(R"(strftime('%Y', %1) = strftime('%Y', datetime('now', '-1 year')))").arg(addedStrQuery);
				break;
			case imtbase::ITimeFilterParam::IM_FOR:
				timeFilterQuery += QStringLiteral(R"((%1 >= datetime('now', '-1 year') AND %1 <= datetime('now')))").arg(addedStrQuery);
				break;
			}
			break;
		}

		if (timeFilterQuery.isEmpty()){
			imtbase::CTimeRange timeRange = timeFilter.GetTimeRange();
			if (!timeRange.IsNull()){
				timeFilterQuery += QStringLiteral(R"(date(%1) >= date('%2') AND date(%1) <= date('%3'))")
				.arg(addedStrQuery, timeRange.GetBeginTime().toString(Qt::ISODate), timeRange.GetEndTime().toString(Qt::ISODate));
			}
		}

		return true;
	}

	switch (timeFilter.GetTimeUnit()){
	case imtbase::ITimeFilterParam::TU_CUSTOM:
		break;
	case imtbase::ITimeFilterParam::TU_HOUR:
		switch(timeFilter.GetInterpretationMode()){
		case imtbase::ITimeFilterParam::IM_CURRENT:
			timeFilterQuery += QStringLiteral(R"((date_trunc('hour', %1) = date_trunc('hour', current_timestamp at time zone 'utc')))").arg(timeFieldId);
			break;
		case imtbase::ITimeFilterParam::IM_LAST:
			timeFilterQuery += QStringLiteral(R"((date_trunc('hour', %1) = date_trunc('hour', current_timestamp at time zone 'utc') - interval '1 hour'))").arg(timeFieldId);
			break;
		case imtbase::ITimeFilterParam::IM_FOR:
			timeFilterQuery += QStringLiteral(R"((%1 >= current_timestamp at time zone 'utc' - interval '1 hour' and %1 <= current_timestamp at time zone 'utc'))").arg(timeFieldId);
			break;
		}
		break;
	case imtbase::ITimeFilterParam::TU_DAY:
		switch(timeFilter.GetInterpretationMode()){
		case imtbase::ITimeFilterParam::IM_CURRENT:
			timeFilterQuery += QStringLiteral(R"((date_trunc('day', %1) = date_trunc('day', current_timestamp at time zone 'utc')))").arg(timeFieldId);
			break;
		case imtbase::ITimeFilterParam::IM_LAST:
			timeFilterQuery += QStringLiteral(R"((date_trunc('day', %1) = date_trunc('day', current_timestamp at time zone 'utc') - interval '1 day'))").arg(timeFieldId);
			break;
		case imtbase::ITimeFilterParam::IM_FOR:
			timeFilterQuery += QStringLiteral(R"((%1 >= current_timestamp at time zone 'utc' - interval '1 day' and %1 <= current_timestamp at time zone 'utc'))").arg(timeFieldId);
			break;
		}
		break;
	case imtbase::ITimeFilterParam::TU_WEEK:
		switch(timeFilter.GetInterpretationMode()){
		case imtbase::ITimeFilterParam::IM_CURRENT:
			timeFilterQuery += QStringLiteral(R"((date_trunc('week', %1) = date_trunc('week', current_timestamp at time zone 'utc')))").arg(timeFieldId);
			break;
		case imtbase::ITimeFilterParam::IM_LAST:
			timeFilterQuery += QStringLiteral(R"((date_trunc('week', %1) = date_trunc('week', current_timestamp at time zone 'utc') - interval '1 week'))").arg(timeFieldId);
			break;
		case imtbase::ITimeFilterParam::IM_FOR:
				timeFilterQuery += QStringLiteral(R"((date(%1) >= current_date - interval '6 days' AND date(%1) <= current_date))").arg(timeFieldId);
				break;
			}
		break;
	case imtbase::ITimeFilterParam::TU_MONTH:
		switch(timeFilter.GetInterpretationMode()){
		case imtbase::ITimeFilterParam::IM_CURRENT:
			timeFilterQuery += QStringLiteral(R"((date_trunc('month', %1) = date_trunc('month', current_timestamp at time zone 'utc')))").arg(timeFieldId);
			break;
		case imtbase::ITimeFilterParam::IM_LAST:
			timeFilterQuery += QStringLiteral(R"((date_trunc('month', %1) = date_trunc('month', current_timestamp at time zone 'utc') - interval '1 month'))").arg(timeFieldId);
			break;
		case imtbase::ITimeFilterParam::IM_FOR:
			timeFilterQuery += QStringLiteral(R"((%1 >= current_timestamp at time zone 'utc' - interval '1 month' and %1 <= current_timestamp at time zone 'utc'))").arg(timeFieldId);
			break;
		}
		break;
	case imtbase::ITimeFilterParam::TU_YEAR:
		switch(timeFilter.GetInterpretationMode()){
		case imtbase::ITimeFilterParam::IM_CURRENT:
			timeFilterQuery += QStringLiteral(R"((date_trunc('year', %1) = date_trunc('year', current_timestamp at time zone 'utc')))").arg(timeFieldId);
			break;
		case imtbase::ITimeFilterParam::IM_LAST:
			timeFilterQuery += QStringLiteral(R"((date_trunc('year', %1) = date_trunc('year', current_timestamp at time zone 'utc') - interval '1 year'))").arg(timeFieldId);
			break;
		case imtbase::ITimeFilterParam::IM_FOR:
			timeFilterQuery += QStringLiteral(R"((%1 >= current_timestamp at time zone 'utc' - interval '1 year' and %1 <= current_timestamp at time zone 'utc'))").arg(timeFieldId);
			break;
		}
		break;
	}

	if (timeFilterQuery.isEmpty()){
		imtbase::CTimeRange timeRange = timeFilter.GetTimeRange();
		if (!timeRange.IsNull()){
			timeFilterQuery += QStringLiteral(R"(date(%1) >= date('%2') AND date(%1) <= date('%3'))")
								.arg(timeFieldId, timeRange.GetBeginTime().toString(Qt::ISODateWithMs), timeRange.GetEndTime().toString(Qt::ISODateWithMs));
		}
	}

	return true;
}


// protected methods

bool CSqlDatabaseDocumentDelegateCompBase::CreateObjectFilterQuery(const imtbase::IComplexCollectionFilter& collectionFilter, QString& filterQuery) const
{
	const bool isSqlite = IsSQLite();
	const QString entityIdExpression = isSqlite
				? QStringLiteral(R"(root."%1")").arg(QString::fromUtf8(s_documentIdColumn))
				: QStringLiteral(R"(root."%1"::text)").arg(QString::fromUtf8(s_documentIdColumn));

	filterQuery = CreateComplexFilterQuery(
				collectionFilter,
				entityIdExpression,
				[this, isSqlite](QString& query)
				{
					SubstituteFieldIds(query, !isSqlite);
				});

	return true;
}


bool CSqlDatabaseDocumentDelegateCompBase::CreateTextFilterQuery(
			const imtbase::IComplexCollectionFilter& collectionFilter,
			QString& textFilterQuery) const
{
	textFilterQuery.clear();

	const bool useDataMeta = m_useDataMetaInfoAttrPtr.IsValid() ? *m_useDataMetaInfoAttrPtr : false;
	const QString jsonKey = useDataMeta ? s_dataMetaInfoColumn : s_documentColumn;

	const QByteArray driverId = m_databaseEngineCompPtr->GetDatabaseDriverId().toUpper();
	const bool isSQLite = (driverId == "QSQLITE");

	QString textFilter = collectionFilter.GetTextFilter();
	if (textFilter.isEmpty()){
		return true;
	}

	textFilter.replace('\'', QLatin1String("''"));
	const QString likePattern = QStringLiteral("%%%1%%").arg(textFilter);

	auto makeLikeCondition = [&](const QString& expression) -> QString
	{
		if (isSQLite){
			return QStringLiteral("LOWER(%1) LIKE LOWER('%2')")
				.arg(expression, likePattern);
		}

		return QStringLiteral("%1 ILIKE '%2'")
			.arg(expression, likePattern);
	};

	for (const imtbase::IComplexCollectionFilter::FieldInfo& info : collectionFilter.GetFields()){
		if (!(info.metaInfo.flags & imtbase::IComplexCollectionFilter::SO_TEXT_FILTER)){
			continue;
		}

		if (!textFilterQuery.isEmpty()){
			textFilterQuery += QStringLiteral(" OR ");
		}

		if (info.metaInfo.type == imtbase::IComplexCollectionFilter::FT_SCALAR){
			if (s_filterableColumns.contains(info.id)){
				textFilterQuery += makeLikeCondition(
					QStringLiteral(R"(root."%1")").arg(info.id));
			}
			else{
				textFilterQuery += makeLikeCondition(
					CreateJsonExtractSql(jsonKey, info.id, QMetaType::QString, "root"));
			}
		}
		else if (info.metaInfo.type == imtbase::IComplexCollectionFilter::FT_ARRAY){
			QString expr;
			if (isSQLite){
				expr = QStringLiteral(
					"EXISTS ("
					"SELECT 1 "
					"FROM json_each(%1) AS elem "
					"WHERE %2"
					")")
					.arg(
						CreateJsonExtractSql(jsonKey, info.id, QMetaType::QJsonArray, "root"),
						makeLikeCondition(QStringLiteral("elem.value"))
					);
			}
			else{
				expr = QStringLiteral(
					"EXISTS ("
					"SELECT 1 "
					"FROM jsonb_array_elements_text(%1) AS elem "
					"WHERE %2"
					")")
					.arg(
						CreateJsonExtractSql(jsonKey, info.id, QMetaType::QJsonArray, "root"),
						makeLikeCondition(QStringLiteral("elem"))
					);
			}

			textFilterQuery += expr;
		}
		else{
			qWarning() << "Unable to create text filter: unsupported field type:" << info.id << info.metaInfo.type;
			return false;
		}
	}

	return true;
}


void CSqlDatabaseDocumentDelegateCompBase::SubstituteFieldIds(QString& query, bool /*castToStr*/) const
{
	Q_ASSERT(!query.isEmpty());

	const QRegularExpression regexp(
		R"re((?=(?:[^']*'[^']*')*[^']*$)(?:(?<=\s)|(?<=\()|^)"([^"]+)"(?=(?:::[A-Za-z_][A-Za-z0-9_]*)?[\s=)\,]|$))re"
	);

	QStringList list;

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
	QRegularExpressionMatchIterator iterator = regexp.globalMatch(query);
	while (iterator.hasNext()){
		const QRegularExpressionMatch& match = iterator.next();
		
		QStringList capturedList = match.capturedTexts();
		list.append(capturedList.first());
	}
#else
	auto results = regexp.globalMatch(query);
	for (const QRegularExpressionMatch& match : results){
		QStringList capturedList = match.capturedTexts();
		list.append(capturedList.first());
	}
#endif
	list.removeDuplicates();

	bool useDataMeta = m_useDataMetaInfoAttrPtr.IsValid() ? *m_useDataMetaInfoAttrPtr : false;
	QString jsonKey = useDataMeta ? s_dataMetaInfoColumn : s_documentColumn;

	for (const QString& item : list){
		QString substitute = item;
		substitute.replace("\"", "");

		if (!s_filterableColumns.contains(substitute)){
			if (IsArrayOperation(query, substitute)){
				substitute = CreateJsonExtractSql(jsonKey, substitute, QMetaType::QJsonArray, "root");
			}
			else{
				substitute = CreateJsonExtractSql(jsonKey, substitute, QMetaType::QString, "root");
			}
			query.replace(item, substitute);
		}
		else if (substitute != s_addedColumn){
			substitute = QStringLiteral("root.%1").arg(item);
			query.replace(item, substitute);
		}
	}
}


QByteArray CSqlDatabaseDocumentDelegateCompBase::GetObjectSelectionQuery(const QByteArray& objectId, const iprm::IParamsSet* paramsPtr) const
{
	QString documentFilterQuery;
	if (paramsPtr != nullptr){
		const iprm::IParamsSet::Ids paramIds = paramsPtr->GetParamIds();
		if (paramIds.contains(QByteArrayLiteral("DocumentFilter"))){
			iprm::TParamsPtr<imtcol::IDocumentCollectionFilter> documentFilterParamPtr(paramsPtr, QByteArrayLiteral("DocumentFilter"));
			if (documentFilterParamPtr.IsValid()){
				CreateDocumentCollectionFilterQuery(*documentFilterParamPtr.GetPtr(), documentFilterQuery);
			}
		}
	}

	if (documentFilterQuery.isEmpty()){
		documentFilterQuery = QStringLiteral(R"(root."%1" = 'Active')").arg(s_stateColumn);
	}

	QString schemaPrefix;
	if (m_tableSchemaAttrPtr.IsValid()){
		schemaPrefix = QStringLiteral("%1.").arg(*m_tableSchemaAttrPtr);
	}

	// The id comes from the client. An id that is no UUID is compared as text: a uuid column finds nothing instead of failing
	const QString escapedObjectId = imtdb::EscapeSql(QString::fromUtf8(objectId));
	const bool isUuid = !QUuid::fromString(QString::fromUtf8(objectId)).isNull();

	if (IsSQLite()){
		return QStringLiteral(R"(
		SELECT
			root.*,
			root1."TimeStamp" AS "Added"
		FROM %1 "%2" AS root
		LEFT JOIN %1 "%2" AS root1
			ON root1."%4" = root."%4"
		   AND %7 = 1
		WHERE (%3)
		  AND root."%4" = '%5'
		ORDER BY %6 DESC;
	)")
				.arg(
					/*1*/ schemaPrefix,
					/*2*/ *m_tableNameAttrPtr,
					/*3*/ documentFilterQuery,
					/*4*/ s_documentIdColumn,
					/*5*/ escapedObjectId,
					/*6*/ CreateJsonExtractSql(
						s_revisionInfoColumn,
						s_revisionNumberKey,
						QMetaType::Int,
						"root"),
					/*7*/ CreateJsonExtractSql(
						s_revisionInfoColumn,
						s_revisionNumberKey,
						QMetaType::Int,
						"root1"))
				.toUtf8();
	}

	return QStringLiteral(R"(
			SELECT root.*, root1."TimeStamp" as "Added"
			FROM %1 "%2" as root
			LEFT JOIN (
				SELECT
					"%4", "%5"
				FROM %1 "%2"
				WHERE %7 = 1
			) AS root1 ON root1."%4" = root."%4"
			WHERE (%3) AND root."%4"%9 = '%6' ORDER BY %8 DESC)")
			.arg(
				/*1*/ schemaPrefix,
				/*2*/ *m_tableNameAttrPtr,
				/*3*/ documentFilterQuery,
				/*4*/ s_documentIdColumn,
				/*5*/ s_lastModifiedColumn,
				/*6*/ escapedObjectId,
				/*7*/ CreateJsonExtractSql(s_revisionInfoColumn, s_revisionNumberKey, QMetaType::Int),
				/*8*/ CreateJsonExtractSql(s_revisionInfoColumn, s_revisionNumberKey, QMetaType::Int, QStringLiteral("root")),
				/*9*/ isUuid ? QString() : QStringLiteral("::text")
			).toUtf8();
}


QByteArray CSqlDatabaseDocumentDelegateCompBase::CreateJoinTablesQuery() const
{
	return QByteArray();
}


QByteArray CSqlDatabaseDocumentDelegateCompBase::GetCustomColumnsQuery() const
{
	return QByteArray();
}


bool CSqlDatabaseDocumentDelegateCompBase::CreateDocumentCollectionFilterQuery(
			const imtcol::IDocumentCollectionFilter& documentCollectionFilter,
			QString& documentFilterQuery) const
{
	QStringList conditions;

	// DocumentId
	QByteArray documentId = documentCollectionFilter.GetDocumentId();
	if (!documentId.isEmpty()){
		conditions << QStringLiteral(R"(root."%1" = '%2')").arg(s_documentIdColumn, SqlEncode(documentId));
	}

	// Document States
	QStringList stateConditions;
	imtcol::IDocumentCollectionFilter::DocumentStates states = documentCollectionFilter.GetDocumentStates();

	if (states.contains(imtcol::IDocumentCollectionFilter::DS_ACTIVE)){
		stateConditions << QStringLiteral(R"(root."%1" = 'Active')").arg(s_stateColumn);
	}

	if (states.contains(imtcol::IDocumentCollectionFilter::DS_INACTIVE)){
		stateConditions << QStringLiteral(R"(root."%1" = 'InActive')").arg(s_stateColumn);
	}

	if (states.contains(imtcol::IDocumentCollectionFilter::DS_DISABLED)){
		stateConditions << QStringLiteral(R"(root."%1" = 'Disabled')").arg(s_stateColumn);
	}

	if (!stateConditions.isEmpty()){
		conditions << "(" + stateConditions.join(" OR ") + ")";
	}

	if (!conditions.isEmpty()){
		documentFilterQuery = conditions.join(" AND ");
		return true;
	}

	documentFilterQuery.clear();
	return false;
}


bool CSqlDatabaseDocumentDelegateCompBase::CreateDocumentIdFilterQuery(
			const imtcol::IDocumentIdFilter& documentIdFilter,
			QString& documentIdFilterQuery) const
{
	imtcol::IDocumentIdFilter::ConditionType conditionType = documentIdFilter.GetConditionType();
	if (conditionType == imtcol::IDocumentIdFilter::CT_NONE){
		// No filter requested — caller skips adding the clause.
		return true;
	}

	const QByteArrayList documentIds = documentIdFilter.GetDocumentIds();
	if (documentIds.isEmpty()){
		return true;
	}

	QString conditionStr;
	switch (conditionType){
	case imtcol::IDocumentIdFilter::CT_IN:
		conditionStr = QStringLiteral("IN");
		break;
	case imtcol::IDocumentIdFilter::CT_NOT_IN:
		conditionStr = QStringLiteral("NOT IN");
		break;
	default:
		break;
	}
	
	documentIdFilterQuery = QStringLiteral(R"(root."DocumentId" %1 (%2))").arg(conditionStr, SqlValueList(documentIds));

	return true;
}


bool CSqlDatabaseDocumentDelegateCompBase::IsArrayOperation(
			const QString& query,
			const QString& field) const
{
	const QString escapedField = QRegularExpression::escape(field);

	static const QString operatorsPattern =
			R"("%1"\s*(\?\&|\?\||\?|@>|<@))";
	QRegularExpression reOperators(operatorsPattern.arg(escapedField));
	if (reOperators.match(query).hasMatch()) {
		return true;
	}

	static const QString functionsPattern =
				R"(jsonb_array_elements(_text)?\s*\(\s*"%1"\s*\))"
				R"(|jsonb_array_length\s*\(\s*"%1"\s*\))";

	QRegularExpression reFunctions(
				functionsPattern.arg(escapedField),
				QRegularExpression::CaseInsensitiveOption
				);

	return reFunctions.match(query).hasMatch();
}


bool CSqlDatabaseDocumentDelegateCompBase::IsSQLite() const
{
	if (!m_databaseEngineCompPtr.IsValid()){
		return false;
	}

	return m_databaseEngineCompPtr->GetDatabaseDriverId().compare(
				QByteArrayLiteral("QSQLITE"), Qt::CaseInsensitive) == 0;
}


QString CSqlDatabaseDocumentDelegateCompBase::GetDocumentIdTextExpression() const
{
	return IsSQLite()
				? QStringLiteral(R"(root."%1")").arg(s_documentIdColumn)
				: QStringLiteral(R"(root."%1"::text)").arg(s_documentIdColumn);
}


QByteArray CSqlDatabaseDocumentDelegateCompBase::LoadTenantTableScript(const QString& fileName) const
{
	if (!m_databaseEngineCompPtr.IsValid()){
		return QByteArray();
	}

	const QString scriptPath = GetSqlResourcePath(*m_databaseEngineCompPtr, fileName);
	QFile scriptFile(scriptPath);
	if (!scriptFile.open(QFile::ReadOnly)){
		qWarning() << __FILE__ << __LINE__
				   << "\n\t|" << fileName << "could not be loaded from" << scriptPath;
		return QByteArray();
	}

	QByteArray script = scriptFile.readAll();
	scriptFile.close();

	const QByteArray tableScheme = GetTableScheme();
	script.replace("${TableScheme}", tableScheme.isEmpty() ? QByteArrayLiteral("public") : tableScheme);

	return script;
}


} // namespace imtdb
