// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CDocumentPublicationComp.h>


// Qt includes
#include <QtCore/QDateTime>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlRecord>

// ACF includes
#include <istd/CChangeNotifier.h>

// ImtCore includes
#include <imtbase/ICollectionInfo.h>
#include <imtdb/imtdb.h>


namespace imtauthdb
{


// reimplemented (imtauth::IDocumentPublication)

bool CDocumentPublicationComp::GetPublications(const QByteArrayList& documentIds, Publications& publications) const
{
	publications.clear();

	if (!m_databaseEngineCompPtr.IsValid() || !m_objectDelegateCompPtr.IsValid()){
		return false;
	}

	if (documentIds.isEmpty()){
		return true;
	}

	const QString query = QStringLiteral(R"(SELECT "EntityId", "IsReadOnly", "IsRemovable" FROM %1 WHERE "EntityType" = '%2' AND "EntityId" IN (%3);)")
				.arg(
							GetPublicationTableName(),
							GetEntityType(),
							imtdb::SqlValueList(documentIds));

	QSqlError sqlError;
	QSqlQuery sqlQuery = m_databaseEngineCompPtr->ExecSqlQuery(query.toUtf8(), &sqlError);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "Document publication");

		return false;
	}

	while (sqlQuery.next()){
		const QSqlRecord record = sqlQuery.record();
		const QByteArray documentId = imtdb::VariantToByteArray(record.value(QStringLiteral("EntityId")));
		if (documentId.isEmpty()){
			continue;
		}

		PublicationInfo publicationInfo;
		publicationInfo.isReadOnly = record.value(QStringLiteral("IsReadOnly")).toInt() != 0;
		publicationInfo.isRemovable = record.value(QStringLiteral("IsRemovable")).toInt() != 0;
		publications.insert(documentId, publicationInfo);
	}

	return true;
}


bool CDocumentPublicationComp::PublishDocuments(
			const QByteArrayList& documentIds,
			const PublicationInfo& publicationInfo,
			const imtbase::IOperationContext* operationContextPtr)
{
	if (!m_databaseEngineCompPtr.IsValid() || !m_objectDelegateCompPtr.IsValid() || !m_collectionCompPtr.IsValid()){
		return false;
	}

	if (documentIds.isEmpty()){
		return false;
	}

	const QByteArray userId = operationContextPtr != nullptr ? operationContextPtr->GetOperationOwnerId().id : QByteArray();
	const QString publishedBy = userId.isEmpty()
				? QStringLiteral("NULL")
				: QStringLiteral("'%1'").arg(imtdb::SqlEncode(QString::fromUtf8(userId)));
	const QString publishedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
	const QString isReadOnly = publicationInfo.isReadOnly ? QStringLiteral("1") : QStringLiteral("0");
	const QString isRemovable = publicationInfo.isRemovable ? QStringLiteral("1") : QStringLiteral("0");

	QStringList rows;
	for (const QByteArray& documentId : documentIds){
		rows.append(QStringLiteral("('%1', '%2', %3, %4, %5, '%6')")
					.arg(
								GetEntityType(),
								imtdb::SqlEncode(QString::fromUtf8(documentId)),
								isReadOnly,
								isRemovable,
								publishedBy,
								publishedAt));
	}

	// One statement: the documents get their publication together or not at all. A public document keeps the time and the author of its publication
	const QString query = QStringLiteral(R"(INSERT INTO %1 ("EntityType", "EntityId", "IsReadOnly", "IsRemovable", "PublishedByUserId", "PublishedAt") VALUES %2 ON CONFLICT ("EntityType", "EntityId") DO UPDATE SET "IsReadOnly" = excluded."IsReadOnly", "IsRemovable" = excluded."IsRemovable";)")
				.arg(
							GetPublicationTableName(),
							rows.join(QStringLiteral(", ")));

	return ExecPublicationChange(query, documentIds, operationContextPtr);
}


bool CDocumentPublicationComp::WithdrawDocuments(const QByteArrayList& documentIds, const imtbase::IOperationContext* operationContextPtr)
{
	if (!m_databaseEngineCompPtr.IsValid() || !m_objectDelegateCompPtr.IsValid() || !m_collectionCompPtr.IsValid()){
		return false;
	}

	if (documentIds.isEmpty()){
		return false;
	}

	const QString query = QStringLiteral(R"(DELETE FROM %1 WHERE "EntityType" = '%2' AND "EntityId" IN (%3);)")
				.arg(
							GetPublicationTableName(),
							GetEntityType(),
							imtdb::SqlValueList(documentIds));

	return ExecPublicationChange(query, documentIds, operationContextPtr);
}


// private methods

bool CDocumentPublicationComp::ExecPublicationChange(const QString& query, const QByteArrayList& documentIds, const imtbase::IOperationContext* operationContextPtr)
{
	// The lists of the other spaces hold other documents now: they read themselves again
	imtbase::ICollectionInfo::MultiElementNotifierInfo notifierInfo;
	notifierInfo.elementIds = documentIds;

	istd::IChangeable::ChangeSet changeSet(istd::IChangeable::CF_ANY);
	changeSet.SetChangeInfo(imtbase::ICollectionInfo::CN_ALL_CHANGED, QVariant::fromValue(notifierInfo));

	if (operationContextPtr != nullptr){
		changeSet.SetChangeInfo(
					imtbase::IOperationContext::OPERATION_CONTEXT_INFO,
					QVariant::fromValue<imtbase::IOperationContext::OperationContextInfo>(operationContextPtr->GetOperationOwnerId()));
	}

	istd::CChangeNotifier changeNotifier(m_collectionCompPtr.GetPtr(), &changeSet);

	QSqlError sqlError;
	m_databaseEngineCompPtr->ExecSqlQuery(query.toUtf8(), &sqlError);
	if (sqlError.type() != QSqlError::NoError){
		changeNotifier.Abort();

		SendErrorMessage(0, sqlError.text(), "Document publication");

		return false;
	}

	return true;
}


QString CDocumentPublicationComp::GetPublicationTableName() const
{
	if (m_tableSchemaAttrPtr.IsValid() && !(*m_tableSchemaAttrPtr).isEmpty()){
		return QStringLiteral(R"(%1."DocumentPublications")").arg(QString::fromUtf8(*m_tableSchemaAttrPtr));
	}

	return QStringLiteral(R"("DocumentPublications")");
}


QString CDocumentPublicationComp::GetEntityType() const
{
	return imtdb::SqlEncode(QString::fromUtf8(m_objectDelegateCompPtr->GetTableName()));
}


} // namespace imtauthdb


