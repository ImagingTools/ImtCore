// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdb/CSqlDatabaseDocumentDelegateLegacyComp.h>


// Qt includes
#include <QtCore/QFile>
#include <QtCore/QBuffer>

// ACF includes
#include <istd/TOptDelPtr.h>
#include <istd/CSystem.h>
#include <istd/CCrcCalculator.h>
#include <iser/IVersionInfo.h>
#include <iprm/TParamsPtr.h>

// ImtCore includes
#include <imtbase/imtbase.h>
#include <imtbase/ICollectionFilter.h>
#include <imtbase/COperationChanges.h>
#include <imtdb/imtdb.h>

namespace imtdb
{


static const QByteArray s_documentIdColumn = "DocumentId";
static const QByteArray s_idColumn = "Id";
static const QByteArray s_ownerNameColumn = "OwnerName";
static const QByteArray s_softwareVersionColumn = "SoftwareVersion";


// public methods

// reimplemented (imtdb::ISqlDatabaseObjectDelegate)

QByteArray CSqlDatabaseDocumentDelegateLegacyComp::GetSelectionQuery(
			const QByteArray& objectId,
			int offset,
			int count,
			const iprm::IParamsSet* paramsPtr) const
{
	if (!objectId.isEmpty()){
		QString baseQuery = GetBaseSelectionQuery();

		return QString(
			baseQuery + QStringLiteral(R"( AND "%1"."Id" = '%2')").arg(*m_tableNameAttrPtr, objectId)).toUtf8();
	}

	return BaseClass::GetSelectionQuery(objectId, offset, count, paramsPtr);
}


QString CSqlDatabaseDocumentDelegateLegacyComp::GetRevisionUserName(const imtbase::IOperationContext* operationContextPtr) const
{
	if (operationContextPtr != nullptr){
		const imtbase::IOperationContext::IdentifableObjectInfo ownerInfo = operationContextPtr->GetOperationOwnerId();
		if (!ownerInfo.name.isEmpty()){
			return ownerInfo.name;
		}
	}

	if (m_loginCompPtr.IsValid()){
		const iauth::CUser* userPtr = m_loginCompPtr->GetLoggedUser();
		if (userPtr != nullptr){
			return userPtr->GetUserName();
		}
	}

	return QString();
}


QString CSqlDatabaseDocumentDelegateLegacyComp::GetRevisionSoftwareVersion() const
{
	if (!m_versionInfoCompPtr.IsValid()){
		return QString();
	}

	quint32 versionNumber = 0;
	if (m_versionInfoCompPtr->GetVersionNumber(*m_mainSoftwareVersionIdAttrPtr, versionNumber)){
		return m_versionInfoCompPtr->GetEncodedVersionName(*m_mainSoftwareVersionIdAttrPtr, versionNumber);
	}

	return QString();
}


void CSqlDatabaseDocumentDelegateLegacyComp::AddRevisionChanges(
			const imtbase::IOperationContext* operationContextPtr,
			QString& revisionColumns,
			QString& revisionValues) const
{
	const QByteArray& columnId = *m_revisionChangesColumnIdAttrPtr;
	if (columnId.isEmpty()){
		return;
	}

	const QByteArray changes = imtbase::COperationChanges::ToJson(operationContextPtr, m_versionInfoCompPtr.GetPtr());
	if (changes.isEmpty()){
		return;
	}

	revisionColumns += QStringLiteral(R"(, "%1")").arg(QString::fromUtf8(columnId));
	revisionValues += QStringLiteral(", '%1'").arg(SqlEncode(QString::fromUtf8(changes)));
}


istd::IChangeableUniquePtr CSqlDatabaseDocumentDelegateLegacyComp::CreateObjectFromRecord(
			const QSqlRecord& record,
			const iprm::IParamsSet* /*paramsPtr*/) const
{
	if (!m_databaseEngineCompPtr.IsValid()){
		Q_ASSERT_X(false, "CSqlDatabaseDocumentDelegateLegacyComp::CreateObjectFromRecord", "No database engine was registered");

		return nullptr;
	}

	if (!m_documentFactoriesCompPtr.IsValid()){
		Q_ASSERT_X(false, "CSqlDatabaseDocumentDelegateLegacyComp::CreateObjectFromRecord", "No document factories were registered");

		return nullptr;
	}

	QByteArray typeId = GetObjectTypeId(GetObjectIdFromRecord(record));

	istd::IChangeableUniquePtr documentPtr = CreateObject(typeId);
	if (!documentPtr.IsValid()){
		const QByteArray errorMessage = QStringLiteral("Document instance could not be created for the type: '%1'").arg(typeId).toUtf8();
		Q_ASSERT_X(false, "CSqlDatabaseDocumentDelegateLegacyComp::CreateObjectFromRecord", errorMessage.constData());

		return nullptr;
	}

	if (record.contains(QString(*m_documentContentColumnIdAttrPtr))){
		QByteArray documentContent = record.value(QString(*m_documentContentColumnIdAttrPtr)).toByteArray();

		documentContent = QByteArray::fromBase64(documentContent);

		if (ReadDataFromMemory(typeId, documentContent, *documentPtr)){
			return documentPtr;
		}
	}

	return nullptr;
}


imtdb::IDatabaseObjectDelegate::NewObjectQuery CSqlDatabaseDocumentDelegateLegacyComp::CreateNewObjectQuery(
			const QByteArray& typeId,
			const QByteArray& proposedObjectId,
			const QString& objectName,
			const QString& objectDescription,
			const istd::IChangeable* valuePtr,
			const imtbase::IOperationContext* operationContextPtr) const
{
	NewObjectQuery retVal;

	istd::TOptDelPtr<const istd::IChangeable> workingDocumentPtr;
	istd::IChangeableUniquePtr documentInstancePtr;

	// If the document value is not null, use this for saving into the database. This is the use case 'Insert an existing document into the database':
	if (valuePtr != nullptr){
		workingDocumentPtr.SetPtr(valuePtr, false);
	}
	// Otherwise create a new document instance of the related type:
	else{
		documentInstancePtr = CreateObject(typeId);

		workingDocumentPtr.SetPtr(documentInstancePtr.GetPtr(), false);
	}

	quint32 checksum = 0;
	QByteArray documentContent;

	// Even if we use the external document storage, we should write the data to memory for CRC-checksum calculation:
	if (workingDocumentPtr.IsValid()){
		if (!WriteDataToMemory(typeId, *workingDocumentPtr, documentContent)){
			SendCriticalMessage(0, "Document data could not be written to the memory");

			return retVal;
		}

		checksum = istd::CCrcCalculator::GetCrcFromData((const quint8*)documentContent.constData(), imtbase::narrow_cast<int>(documentContent.size()));
	}
	else{
		SendCriticalMessage(0, "Document instance is invalid. SQL-query could not be created");
	}

	// Create the document-ID:
	QByteArray objectId = proposedObjectId.isEmpty() ? QUuid::createUuid().toByteArray(QUuid::WithoutBraces) : proposedObjectId;

	// Create ID for the document data revision:
	QByteArray revisionUuid = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);

	// Insert new entry into the document list table:
	retVal.query = QStringLiteral(R"(INSERT INTO "%1"("Id", "%2", "Name", "Description", "Added", "LastRevisionId") VALUES('%3', '%4', '%5', '%6', '%7', '%8');)")
				.arg(
							*m_tableNameAttrPtr,
							*m_objectTypeIdColumnAttrPtr,
							EscapeSql(QString::fromUtf8(objectId)),
							EscapeSql(QString::fromUtf8(typeId)),
							SqlEncode(objectName),
							SqlEncode(objectDescription),
							QDateTime::currentDateTime().toString(Qt::ISODate),
							revisionUuid)
				.toUtf8();

	// Insert new entry into the document data revision table:
	QString revisionColumns = QStringLiteral(R"("Id", "%1", "%2", "RevisionNumber", "Comment", "LastModified", "Checksum")")
				.arg(
							s_documentIdColumn,
							*m_documentContentColumnIdAttrPtr);
	QString revisionValues = QStringLiteral("'%1', '%2', '%3', '%4', '%5', '%6', %7")
				.arg(
							revisionUuid,
							EscapeSql(QString::fromUtf8(objectId)),
							documentContent.toBase64(),
							QString::number(1),
							SqlEncode(QObject::tr("Initial revision")),
							QDateTime::currentDateTime().toString(Qt::ISODate),
							QString::number(checksum));
	revisionColumns += QStringLiteral(R"(, "%1")").arg(s_ownerNameColumn);
	revisionValues += QStringLiteral(", '%1'").arg(SqlEncode(GetRevisionUserName(operationContextPtr)));
	revisionColumns += QStringLiteral(R"(, "%1")").arg(s_softwareVersionColumn);
	revisionValues += QStringLiteral(", '%1'").arg(SqlEncode(GetRevisionSoftwareVersion()));
	AddRevisionChanges(operationContextPtr, revisionColumns, revisionValues);
	retVal.query += QStringLiteral(R"(INSERT INTO "%1"(%2) VALUES(%3);)")
				.arg(
							*m_revisionsTableNameAttrPtr,
							revisionColumns,
							revisionValues)
				.toUtf8();

	if (m_metaInfoTableDelegateCompPtr.IsValid()){
		idoc::MetaInfoPtr metaInfoPtr = m_metaInfoTableDelegateCompPtr->CreateMetaInfo(valuePtr, typeId);
		if (metaInfoPtr.IsValid()){
			retVal.query += "\n";

			QByteArrayList columnIds = { "\"" + s_idColumn + "\"", "\"RevisionId\"" };
			columnIds += m_metaInfoTableDelegateCompPtr->GetColumnIds();

			QStringList tableValues;
			tableValues.push_back("'" + QUuid::createUuid().toString(QUuid::WithoutBraces) + "'");
			tableValues.push_back("'" + QString(revisionUuid) + "'");

			for (const QByteArray& columnId : m_metaInfoTableDelegateCompPtr->GetColumnIds()){
				QVariant data = metaInfoPtr->GetMetaInfo(m_metaInfoTableDelegateCompPtr->GetMetaInfoType(columnId));

				QString value = m_metaInfoTableDelegateCompPtr->ToTableRepresentation(data, columnId).toString();

				tableValues.push_back("'" + SqlEncode(value) + "'");
			}

			// Insert new entry into the document' meta info table:
			retVal.query += QStringLiteral(R"(INSERT INTO "%1"(%2) VALUES(%3);)")
						.arg(
									*m_metaInfoTableNameAttrPtr,
									columnIds.join(", "),
									tableValues.join(", "))
						.toUtf8();
		}
		else {
			SendErrorMessage(0, "Meta information of the document could not be created", "SQL Database Delegate");

			return imtdb::IDatabaseObjectDelegate::NewObjectQuery();
		}
	}

	retVal.objectName = objectName;

	return retVal;
}


QByteArray CSqlDatabaseDocumentDelegateLegacyComp::CreateDeleteObjectsQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const imtbase::ICollectionInfo::Ids& objectIds,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	if (objectIds.isEmpty()){
		return QByteArray();
	}

	QString query = QString(
						"DELETE FROM \"%1\" WHERE \"%2\" IN (%3);")
						.arg(
							QString::fromUtf8(*m_tableNameAttrPtr),
							QString::fromUtf8(s_idColumn),
							SqlValueList(objectIds)
							);

	return query.toUtf8();
}


QByteArray CSqlDatabaseDocumentDelegateLegacyComp::CreateDeleteObjectSetQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const iprm::IParamsSet* /*paramsPtr*/,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	return QByteArray();
}


QByteArray CSqlDatabaseDocumentDelegateLegacyComp::CreateUpdateObjectQuery(
			const imtbase::IObjectCollection& collection,
			const QByteArray& objectId,
			const istd::IChangeable& object,
			const imtbase::IOperationContext* operationContextPtr,
			bool /*useExternDelegate*/) const
{
	// A write prepared against known revisions (imtbase::IUpdateRevisionBase) is written only if the document still refers to the
	// expected revision as its last one: the document is switched to the new revision only then, and the new revision row
	// takes its document ID from the switched document. Otherwise the document ID is NULL, the column DocumentId of the
	// revisions table (NOT NULL) refuses the row and the transaction is rolled back.
	imtbase::IUpdateRevisionBase::RevisionState revisionBase;
	const auto* revisionBasePtr = dynamic_cast<const imtbase::IUpdateRevisionBase*>(operationContextPtr);
	if (revisionBasePtr != nullptr){
		revisionBase = revisionBasePtr->GetUpdateRevisionBase();
	}

	const bool isRevisionChecked = revisionBase.IsValid();

	quint64 newRevisionNumber = 0;
	if (isRevisionChecked){
		newRevisionNumber = static_cast<quint64>(revisionBase.lastRevision + 1);
	}
	else{
		// Get number of the revisions of the document in the database:
		QByteArray countRevisionsQuery = QStringLiteral(R"(SELECT COUNT(*) FROM "%1" WHERE "%2" = '%3';)")
					.arg(
								*m_revisionsTableNameAttrPtr,
								s_documentIdColumn,
								EscapeSql(QString::fromUtf8(objectId)))
					.toUtf8();

		QSqlError error;
		QSqlQuery countQuery = m_databaseEngineCompPtr->ExecSqlQuery(countRevisionsQuery, &error);

		quint64 revisionsCount = 0;
		if (error.type() == QSqlError::NoError){
			if (countQuery.first()){
				revisionsCount = countQuery.value(0).toULongLong();
			}
		}
		else{
			SendErrorMessage(0, "The number of revisions of the document could not be queried", "Database Manager");

			return QByteArray();
		}

		newRevisionNumber = revisionsCount + 1;
	}

	QByteArray retVal;

	QByteArray typeId = collection.GetObjectTypeId(objectId);

	QByteArray documentContent;
	if (WriteDataToMemory(typeId, object, documentContent)){
		quint32 checksum = istd::CCrcCalculator::GetCrcFromData((const quint8*)documentContent.constData(), imtbase::narrow_cast<int>(documentContent.size()));
		QByteArray revisionUuid = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);

		QString lastRevisionCondition;
		const QString escapedObjectId = EscapeSql(QString::fromUtf8(objectId));
		QString documentIdValue = QStringLiteral("'%1'").arg(escapedObjectId);
		if (isRevisionChecked){
			lastRevisionCondition = QStringLiteral(R"( AND "LastRevisionId" IN (SELECT "%1" FROM "%2" WHERE "%3" = '%4' AND "RevisionNumber" = %5))")
						.arg(
									QString::fromUtf8(s_idColumn),
									QString::fromUtf8(*m_revisionsTableNameAttrPtr),
									QString::fromUtf8(s_documentIdColumn),
									escapedObjectId,
									QString::number(revisionBase.currentRevision));
			documentIdValue = QStringLiteral(R"((SELECT "%1" FROM "%2" WHERE "%1" = '%3' AND "LastRevisionId" = '%4'))")
						.arg(
									QString::fromUtf8(s_idColumn),
									QString::fromUtf8(*m_tableNameAttrPtr),
									escapedObjectId,
									QString::fromUtf8(revisionUuid));
		}

		retVal = QStringLiteral(R"(UPDATE "%1" SET "LastRevisionId" = '%2' WHERE "%3" = '%4'%5;)")
					.arg(
								QString::fromUtf8(*m_tableNameAttrPtr),
								QString::fromUtf8(revisionUuid),
								QString::fromUtf8(s_idColumn),
								escapedObjectId,
								lastRevisionCondition)
					.toUtf8();

		QString operationComment = operationContextPtr != nullptr ? operationContextPtr->GetOperationDescription() : QString();
		QString revisionColumns = QStringLiteral(R"("Id", "%1", "%2", "RevisionNumber", "Comment", "LastModified", "Checksum")")
					.arg(
								s_documentIdColumn,
								*m_documentContentColumnIdAttrPtr);
		QString revisionValues = QStringLiteral("'%1', %2, '%3', '%4', '%5', '%6', %7")
					.arg(
								revisionUuid,
								documentIdValue,
								documentContent.toBase64(),
								QString::number(newRevisionNumber),
								SqlEncode(operationComment),
								QDateTime::currentDateTime().toString(Qt::ISODate),
								QString::number(checksum));
		revisionColumns += QStringLiteral(R"(, "%1")").arg(s_ownerNameColumn);
		revisionValues += QStringLiteral(", '%1'").arg(SqlEncode(GetRevisionUserName(operationContextPtr)));
		revisionColumns += QStringLiteral(R"(, "%1")").arg(s_softwareVersionColumn);
		revisionValues += QStringLiteral(", '%1'").arg(SqlEncode(GetRevisionSoftwareVersion()));
		AddRevisionChanges(operationContextPtr, revisionColumns, revisionValues);
		retVal += QStringLiteral(R"(INSERT INTO "%1"(%2) VALUES(%3);)")
					.arg(
								*m_revisionsTableNameAttrPtr,
								revisionColumns,
								revisionValues)
					.toUtf8();

		if (m_metaInfoTableDelegateCompPtr.IsValid()){
			idoc::MetaInfoPtr metaInfoPtr = m_metaInfoTableDelegateCompPtr->CreateMetaInfo(&object, collection.GetObjectTypeId(objectId));
			if (metaInfoPtr.IsValid()){
				retVal += "\n";

				QByteArrayList columnIds = { "\"" + s_idColumn + "\"", "\"RevisionId\"" };
				columnIds += m_metaInfoTableDelegateCompPtr->GetColumnIds();

				QStringList tableValues;
				tableValues.push_back("'" + QUuid::createUuid().toString(QUuid::WithoutBraces) + "'");
				tableValues.push_back("'" + QString(revisionUuid) + "'");

				for (const QByteArray& columnId : m_metaInfoTableDelegateCompPtr->GetColumnIds()){
					QVariant data = metaInfoPtr->GetMetaInfo(m_metaInfoTableDelegateCompPtr->GetMetaInfoType(columnId));

					QString value = m_metaInfoTableDelegateCompPtr->ToTableRepresentation(data, columnId).toString();

					tableValues.push_back("'" + SqlEncode(value) + "'");
				}

				retVal += QStringLiteral(R"(INSERT INTO "%1"(%2) VALUES(%3);)")
							.arg(
										*m_metaInfoTableNameAttrPtr,
										columnIds.join(", "),
										tableValues.join(", "))
							.toUtf8();
			}
		}
	}

	return retVal;
}


QByteArray CSqlDatabaseDocumentDelegateLegacyComp::CreateRenameObjectQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const QByteArray& objectId,
			const QString& newObjectName,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	QByteArray retVal = QStringLiteral(R"(UPDATE "%1" SET "Name" = '%2' WHERE "%3" = '%4';)")
				.arg(
							*m_tableNameAttrPtr,
							SqlEncode(newObjectName),
							s_idColumn,
							EscapeSql(QString::fromUtf8(objectId)))
				.toUtf8();

	return retVal;
}


QByteArray CSqlDatabaseDocumentDelegateLegacyComp::CreateDescriptionObjectQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const QByteArray& /*objectId*/,
			const QString& /*description*/,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	QByteArray retVal;

	return retVal;
}


bool CSqlDatabaseDocumentDelegateLegacyComp::GetRevisionState(const QByteArray& objectId, imtbase::IUpdateRevisionBase::RevisionState& state) const
{
	state = imtbase::IUpdateRevisionBase::RevisionState();

	if (!m_databaseEngineCompPtr.IsValid() || !m_tableNameAttrPtr.IsValid() || !m_revisionsTableNameAttrPtr.IsValid()){
		return false;
	}

	if (objectId.isEmpty()){
		return true;
	}

	const QString encodedObjectId = EscapeSql(QString::fromUtf8(objectId));
	const QByteArray query = QStringLiteral(
				R"(SELECT (SELECT MAX("RevisionNumber") FROM "%1" WHERE "%2" = '%3') AS "LastRevision", )"
				R"((SELECT MAX("revision"."RevisionNumber") FROM "%1" AS "revision" JOIN "%4" AS "document" )"
				R"(ON "document"."LastRevisionId" = "revision"."%5" WHERE "document"."%5" = '%3') AS "CurrentRevision";)")
				.arg(
					/*1*/ QString::fromUtf8(*m_revisionsTableNameAttrPtr),
					/*2*/ QString::fromUtf8(s_documentIdColumn),
					/*3*/ encodedObjectId,
					/*4*/ QString::fromUtf8(*m_tableNameAttrPtr),
					/*5*/ QString::fromUtf8(s_idColumn)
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

	return true;
}


// reimplemented (imtbase::IRevisionController)

imtbase::IRevisionController::RevisionInfoList CSqlDatabaseDocumentDelegateLegacyComp::GetRevisionInfoList(
			const imtbase::IObjectCollection& /*collection*/,
			const QByteArray& objectId) const
{
	if (!m_databaseEngineCompPtr.IsValid()){
		return imtbase::IRevisionController::RevisionInfoList();
	}

	if ((QString(*m_revisionsTableNameAttrPtr)).isEmpty()){
		return imtbase::IRevisionController::RevisionInfoList();
	}

	const QString changesColumnId = QString::fromUtf8(*m_revisionChangesColumnIdAttrPtr);
	const QString changesColumn = changesColumnId.isEmpty() ? QString() : QStringLiteral(R"(, "%1")").arg(changesColumnId);

	QString revisionListQuery = QStringLiteral(R"(SELECT "RevisionNumber", "LastModified", "Comment", "%1", "%2"%3 from "%4" WHERE "%5" = '%6' ORDER BY "RevisionNumber" DESC)")
				.arg(
							QString::fromUtf8(s_ownerNameColumn),
							QString::fromUtf8(s_softwareVersionColumn),
							changesColumn,
							QString::fromUtf8(*m_revisionsTableNameAttrPtr),
							QString::fromUtf8(s_documentIdColumn),
							EscapeSql(QString::fromUtf8(objectId)));

	QSqlError sqlError;
	QSqlQuery sqlQuery = m_databaseEngineCompPtr->ExecSqlQuery(revisionListQuery.toUtf8(), &sqlError);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "Database collection");

		return imtbase::IRevisionController::RevisionInfoList();
	}

	imtbase::IRevisionController::RevisionInfoList revisionInfoList;

	while (sqlQuery.next()){
		QSqlRecord revisionRecord = sqlQuery.record();
		RevisionInfo revisionInfo;

		if (revisionRecord.contains("RevisionNumber")){
			revisionInfo.revision = revisionRecord.value("RevisionNumber").toLongLong();
		}

		if (revisionRecord.contains("LastModified")){
			revisionInfo.timestamp = revisionRecord.value("LastModified").toDateTime();
		}

		if (revisionRecord.contains("Comment")){
			revisionInfo.comment = revisionRecord.value("Comment").toString();
		}

		revisionInfo.user = revisionRecord.value(QString::fromUtf8(s_ownerNameColumn)).toString();
		revisionInfo.softwareVersion = revisionRecord.value(QString::fromUtf8(s_softwareVersionColumn)).toString();

		if (!changesColumnId.isEmpty()){
			revisionInfo.changes = revisionRecord.value(changesColumnId).toString().toUtf8();
		}

		revisionInfo.isRevisionAvailable = true;
		revisionInfo.isDataAvailable = true;

		revisionInfoList.push_back(revisionInfo);
	}

	return revisionInfoList;
}


bool CSqlDatabaseDocumentDelegateLegacyComp::GetRevisionData(
			const imtbase::IObjectCollection& /*collection*/,
			const imtbase::ICollectionInfo::Id& objectId,
			int revision,
			istd::IChangeableSharedPtr& dataPtr,
			idoc::MetaInfoPtr& dataMetaInfoPtr) const
{
	dataPtr.Reset();
	dataMetaInfoPtr.Reset();
	if (!m_databaseEngineCompPtr.IsValid() || !m_revisionsTableNameAttrPtr.IsValid() ||
		QString(*m_revisionsTableNameAttrPtr).isEmpty() || objectId.isEmpty() || revision <= 0)
	{
		return false;
	}

	QString metaInfoColumns;
	QString metaInfoJoin;
	if (m_metaInfoTableDelegateCompPtr.IsValid()) {
		for (const QByteArray& columnId : m_metaInfoTableDelegateCompPtr->GetColumnIds()) {
			metaInfoColumns += QStringLiteral(R"(, "meta".%1)").arg(QString::fromUtf8(columnId));
		}
		metaInfoJoin = QStringLiteral(R"( LEFT JOIN "%1" AS "meta" ON "revision"."Id" = "meta"."RevisionId")")
						.arg(QString::fromUtf8(*m_metaInfoTableNameAttrPtr));
	}

	const QByteArray query = QStringLiteral(
		R"(SELECT "document".*, "revision"."Document" AS "Document", "revision"."LastModified" AS "LastModified", "revision"."Checksum" AS "Checksum", "revision"."RevisionNumber" AS "RevisionNumber"%1 FROM "%2" AS "document" JOIN "%3" AS "revision" ON "document"."Id" = "revision"."DocumentId"%4 WHERE "document"."Id" = '%5' AND "revision"."RevisionNumber" = %6;)" )
				.arg(
					metaInfoColumns,
					QString::fromUtf8(*m_tableNameAttrPtr),
					QString::fromUtf8(*m_revisionsTableNameAttrPtr),
					metaInfoJoin,
					SqlEncode(QString::fromUtf8(objectId)),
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

	const QByteArray typeId = GetObjectTypeId(GetObjectIdFromRecord(record));
	dataMetaInfoPtr = CreateObjectMetaInfo(typeId);
	if (dataMetaInfoPtr.IsValid() && !SetObjectMetaInfoFromRecord(record, *dataMetaInfoPtr)) {
		dataPtr.Reset();
		dataMetaInfoPtr.Reset();
		return false;
	}

	return true;
}


int CSqlDatabaseDocumentDelegateLegacyComp::BackupRevision(
			const imtbase::IObjectCollection& /*collection*/,
			const imtbase::ICollectionInfo::Id& objectId,
			const QString& userComment) const
{
	if (!m_databaseEngineCompPtr.IsValid()){
		return -1;
	}

	if ((QString(*m_revisionsTableNameAttrPtr)).isEmpty()){
		return -1;
	}

	if (objectId.isEmpty()){
		return -1;
	}

	QByteArray lastRevisionQuery = QStringLiteral(R"(SELECT "%1" from "%2" WHERE "%1" in (SELECT "LastRevisionId" from "%3" WHERE "%1" = '%4'))")
				.arg(
							s_idColumn,
							*m_revisionsTableNameAttrPtr,
							*m_tableNameAttrPtr,
							EscapeSql(QString::fromUtf8(objectId)))
				.toUtf8();

	QByteArray lastRevisionNumberQuery = QStringLiteral(R"(SELECT "RevisionNumber" from "%2" WHERE "%1" in (SELECT "LastRevisionId" from "%3" WHERE "%1" = '%4'))")
				.arg(
							s_idColumn,
							*m_revisionsTableNameAttrPtr,
							*m_tableNameAttrPtr,
							EscapeSql(QString::fromUtf8(objectId)))
				.toUtf8();

	QString escapedComment = SqlEncode(userComment);
	if (escapedComment.length() > *m_maxLengthRevisionCommentAttrPtr){
		escapedComment = escapedComment.left(*m_maxLengthRevisionCommentAttrPtr);
		// Ensure we don't split an escaped quote pair ('')
		while (escapedComment.endsWith(QLatin1Char('\'')) && escapedComment.count(QLatin1Char('\'')) % 2 != 0){
			escapedComment.chop(1);
		}
	}
	QByteArray updateCommentQuery = QStringLiteral(R"(UPDATE "%1" SET "Comment" = '%2' WHERE "%3" in (%4))")
				.arg(
							*m_revisionsTableNameAttrPtr,
							escapedComment,
							s_idColumn,
							lastRevisionQuery)
				.toUtf8();

	m_databaseEngineCompPtr->ExecSqlQuery(updateCommentQuery);

	QSqlQuery queryResult = m_databaseEngineCompPtr->ExecSqlQuery(lastRevisionNumberQuery);
	if (queryResult.next()){
		QSqlRecord record = queryResult.record();
		if (record.contains("RevisionNumber")){
			return record.value("RevisionNumber").toInt();
		}
	}

	return -1;
}


bool CSqlDatabaseDocumentDelegateLegacyComp::RestoreRevision(
			imtbase::IObjectCollection& collection,
			const imtbase::ICollectionInfo::Id& objectId,
			int revision) const
{
	if (!m_databaseEngineCompPtr.IsValid()){
		return false;
	}

	if (!m_documentFactoriesCompPtr.IsValid()){
		return false;
	}

	QString revisionIdQuery  = QStringLiteral(R"(SELECT "%5" from "%1" WHERE "%2" = '%3' AND "RevisionNumber" = %4)")
				.arg(
							*m_revisionsTableNameAttrPtr,
							s_documentIdColumn,
							EscapeSql(QString::fromUtf8(objectId)),
							QString::number(revision),
							s_idColumn);

	QByteArray revisionUuid;
	QSqlQuery queryResult = m_databaseEngineCompPtr->ExecSqlQuery(revisionIdQuery.toUtf8());
	if (queryResult.next()){
		QSqlRecord record = queryResult.record();
		if (record.contains(s_idColumn)){
			revisionUuid = imtdb::VariantToByteArray(record.value(s_idColumn));
		}
	}

	if (revisionUuid.isEmpty()){
		return false;
	}

	QString setActiveRevisionQuery = QStringLiteral(R"(UPDATE "%1" SET "LastRevisionId" = '%2' WHERE "%3" = '%4';)")
				.arg(
							*m_tableNameAttrPtr,
							revisionUuid,
							s_idColumn,
							EscapeSql(QString::fromUtf8(objectId)))
				.toUtf8();

	istd::CChangeNotifier changeNotifier(&collection);

	QSqlError sqlError;
	m_databaseEngineCompPtr->ExecSqlQuery(setActiveRevisionQuery.toUtf8(), &sqlError);

	return sqlError.type() == QSqlError::NoError;
}


bool CSqlDatabaseDocumentDelegateLegacyComp::ExportRevision(
			const imtbase::IObjectCollection& /*collection*/,
			const imtbase::ICollectionInfo::Id& /*objectId*/,
			int /*revision*/,
			const QString& /*filePath*/) const
{
	return false;
}


bool CSqlDatabaseDocumentDelegateLegacyComp::DeleteRevision(
			imtbase::IObjectCollection& /*collection*/,
			const imtbase::ICollectionInfo::Id& /*objectId*/,
			int /*revision*/) const
{
	return false;
}


// protected methods

istd::IChangeableUniquePtr CSqlDatabaseDocumentDelegateLegacyComp::CreateObject(const QByteArray& typeId) const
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


bool CSqlDatabaseDocumentDelegateLegacyComp::WriteDataToMemory(const QByteArray& typeId, const istd::IChangeable& object, QByteArray& data) const
{
	const ifile::IDeviceBasedPersistence* documentPersistencePtr = FindDocumentPersistence(typeId);
	if (documentPersistencePtr == nullptr){
		SendErrorMessage(0, QStringLiteral("Document data could not be written due no persistence was found for the type: %1").arg(typeId));

		return false;
	}

	QBuffer buffer(&data);
	if (!buffer.open(QIODevice::WriteOnly)){
		SendErrorMessage(0, "Failed to open QBuffer for writing");
		return false;
	}

	int operationState = documentPersistencePtr->WriteToDevice(object, buffer, nullptr);
	buffer.close();

	if (operationState != ifile::IDeviceBasedPersistence::Successful){
		return false;
	}

	return true;
}


bool CSqlDatabaseDocumentDelegateLegacyComp::ReadDataFromMemory(const QByteArray& typeId, const QByteArray& data, istd::IChangeable& object) const
{
	const ifile::IDeviceBasedPersistence* documentPersistencePtr = FindDocumentPersistence(typeId);
	if (documentPersistencePtr == nullptr){
		SendErrorMessage(0, QStringLiteral("Document data could not be read due no persistence was found for the type: %1").arg(typeId));

		return false;
	}

	// Use copy to avoid const_cast. QByteArray uses copy-on-write, so this shares data until modified.
	// QBuffer in ReadOnly mode doesn't modify the data, only tracks position internally.
	QByteArray dataCopy = data;
	QBuffer buffer(&dataCopy);
	if (!buffer.open(QIODevice::ReadOnly)){
		SendErrorMessage(0, "Failed to open QBuffer for reading");
		return false;
	}

	int operationState = documentPersistencePtr->ReadFromDevice(object, buffer, nullptr);
	buffer.close();

	if (operationState != ifile::IDeviceBasedPersistence::Successful){
		return false;
	}

	return true;
}


// reimplemented (imtdb::CSqlDatabaseObjectDelegateCompBase)

QString CSqlDatabaseDocumentDelegateLegacyComp::GetBaseSelectionQuery() const
{
	QString metaInfoValuesQuery;
	QString joinMetaInfoQuery;
	if (m_metaInfoTableDelegateCompPtr.IsValid()){
		QByteArrayList columnIds = m_metaInfoTableDelegateCompPtr->GetColumnIds();
		for (int i = 0; i < columnIds.count(); ++i){
			metaInfoValuesQuery += QStringLiteral(R"(, "%1".%2)").arg(*m_metaInfoTableNameAttrPtr, columnIds[i]);
		}

		joinMetaInfoQuery = QStringLiteral(R"(JOIN "%1" ON "%2"."LastRevisionId" = "%1"."RevisionId")")
				.arg(
							*m_metaInfoTableNameAttrPtr,
							*m_tableNameAttrPtr);
	}

	return QStringLiteral(R"(SELECT "%1".*, "%2"."Document", "%2"."LastModified", "%2"."Checksum", "%2"."RevisionNumber", "%2"."Comment" %3 FROM "%1" JOIN "%2" ON "%1"."LastRevisionId" = "%2"."Id" %4)")
		.arg(
					*m_tableNameAttrPtr,
					*m_revisionsTableNameAttrPtr,
					metaInfoValuesQuery,
					joinMetaInfoQuery);
}



bool CSqlDatabaseDocumentDelegateLegacyComp::CreateObjectInfoFromRecord(
			const QByteArray& typeId,
			const QSqlRecord& record,
			idoc::MetaInfoPtr& objectMetaInfoPtr,
			idoc::MetaInfoPtr& collectionItemMetaInfoPtr) const
{
	if (!m_databaseEngineCompPtr.IsValid()){
		return false;
	}

	QByteArray objectId = imtdb::VariantToByteArray(record.value(s_idColumn));

	QByteArray sqlMetaInfoQuery = QStringLiteral(R"(SELECT * FROM "%1" WHERE "RevisionId" = (SELECT "LastRevisionId" FROM "%3" WHERE "Id" = '%2'))")
				.arg(
							*m_metaInfoTableNameAttrPtr,
							EscapeSql(QString::fromUtf8(objectId)),
							*m_tableNameAttrPtr)
				.toUtf8();

	QSqlQuery metaInfoQuery = m_databaseEngineCompPtr->ExecSqlQuery(sqlMetaInfoQuery);
	if (metaInfoQuery.next()){
		QSqlRecord metaInfoRecord = metaInfoQuery.record();

		objectMetaInfoPtr = CreateObjectMetaInfo(typeId);
		if (objectMetaInfoPtr.IsValid()){
			if (!SetObjectMetaInfoFromRecord(metaInfoRecord, *objectMetaInfoPtr)){
				objectMetaInfoPtr.Reset();

				return false;
			}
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



idoc::MetaInfoPtr CSqlDatabaseDocumentDelegateLegacyComp::CreateObjectMetaInfo(const QByteArray& typeId) const
{
	if (m_metaInfoTableDelegateCompPtr.IsValid()){
		return m_metaInfoTableDelegateCompPtr->CreateMetaInfo(nullptr, typeId);
	}

	return idoc::MetaInfoPtr();
}


bool CSqlDatabaseDocumentDelegateLegacyComp::SetObjectMetaInfoFromRecord(const QSqlRecord& record, idoc::IDocumentMetaInfo& metaInfo) const
{
	if (m_metaInfoTableDelegateCompPtr.IsValid()){
		QByteArrayList columnIds = m_metaInfoTableDelegateCompPtr->GetColumnIds();
		for (const QByteArray& columnId : columnIds){
			int metaInfoType = m_metaInfoTableDelegateCompPtr->GetMetaInfoType(columnId);
			if (metaInfoType >= 0){
				QByteArray metaInfoId = QString(columnId).remove("\"").toUtf8();

				if (record.contains(metaInfoId)){
					QVariant data = m_metaInfoTableDelegateCompPtr->FromTableRepresentation(record.value(metaInfoId), metaInfoId);
					if (data.isValid()){
						metaInfo.SetMetaInfo(metaInfoType, data);
					}
				}
			}
		}

		return true;
	}

	return false;
}


// protected methods


QByteArray CSqlDatabaseDocumentDelegateLegacyComp::CreateOperationDescriptionQuery(const QByteArray& objectId, const imtbase::IOperationContext* operationContextPtr) const
{
	if (operationContextPtr != nullptr){
		imtbase::IOperationContext* operationPtr = const_cast<imtbase::IOperationContext*>(operationContextPtr);
		if (operationPtr != nullptr){
			const QString operationDescription = QString::fromUtf8(imtbase::COperationChanges::ToJson(operationContextPtr, m_versionInfoCompPtr.GetPtr()));

			imtbase::IOperationContext::IdentifableObjectInfo objectInfo = operationPtr->GetOperationOwnerId();
			return QStringLiteral(R"(UPDATE "%1" SET "OwnerId" = '%2', "OwnerName" = '%3', "OperationDescription" = '%4' WHERE "IsActive" = true AND "DocumentId" = '%5')")
				.arg(*m_tableNameAttrPtr, objectInfo.id, SqlEncode(objectInfo.name), SqlEncode(operationDescription), objectId)
				.toUtf8();
		}
	}

	return QByteArray();
}


const ifile::IDeviceBasedPersistence* CSqlDatabaseDocumentDelegateLegacyComp::FindDocumentPersistence(const QByteArray& typeId) const
{
	int persistenceIndex = -1;

	if (m_typesCompPtr.IsValid()){
		for (int i = 0; i < m_typesCompPtr->GetOptionsCount(); ++i){
			if (typeId == m_typesCompPtr->GetOptionId(i)){
				persistenceIndex = i;
				break;
			}
		}
	}

	if ((persistenceIndex >= 0) && persistenceIndex < m_documentPersistenceListCompPtr.GetCount()){
		return m_documentPersistenceListCompPtr[persistenceIndex];
	}

	return nullptr;
}


} // namespace imtdb
