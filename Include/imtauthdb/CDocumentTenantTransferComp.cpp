// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CDocumentTenantTransferComp.h>


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QSet>
#include <QtCore/QUuid>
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


// reimplemented (imtauth::IDocumentTenantTransfer)

bool CDocumentTenantTransferComp::GetDocumentOwners(const QByteArrayList& documentIds, DocumentOwners& owners) const
{
	owners.clear();

	if (!m_databaseEngineCompPtr.IsValid() || !m_objectDelegateCompPtr.IsValid()){
		return false;
	}

	if (documentIds.isEmpty()){
		return true;
	}

	const QString query = QStringLiteral(R"(SELECT "EntityId", "TenantId", "TenantType", "CreatedByUserId" FROM %1 WHERE "EntityType" = '%2' AND "EntityId" IN (%3);)")
				.arg(
							GetBindingTableName(),
							GetEntityType(),
							imtdb::SqlValueList(documentIds));

	QSqlError sqlError;
	QSqlQuery sqlQuery = m_databaseEngineCompPtr->ExecSqlQuery(query.toUtf8(), &sqlError);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "Document transfer");

		return false;
	}

	// A document of more than one space, or of a kind of space this version does not know, cannot be told where it is
	QSet<QByteArray> ambiguousIds;
	while (sqlQuery.next()){
		const QSqlRecord record = sqlQuery.record();
		const QByteArray documentId = imtdb::VariantToByteArray(record.value(QStringLiteral("EntityId")));
		const QByteArray tenantId = imtdb::VariantToByteArray(record.value(QStringLiteral("TenantId")));
		if (documentId.isEmpty() || tenantId.isEmpty()){
			continue;
		}

		if (owners.contains(documentId)){
			ambiguousIds.insert(documentId);

			continue;
		}

		// A binding to a kind of space this version does not know tells no space
		DocumentOwner owner;
		owner.tenantId = tenantId;
		if (!imtbase::TenantTypeFromInt(record.value(QStringLiteral("TenantType")).toInt(), owner.tenantType)){
			ambiguousIds.insert(documentId);

			continue;
		}
		owner.createdByUserId = imtdb::VariantToByteArray(record.value(QStringLiteral("CreatedByUserId")));
		owners.insert(documentId, owner);
	}

	for (const QByteArray& documentId : std::as_const(ambiguousIds)){
		owners.remove(documentId);
	}

	return true;
}


bool CDocumentTenantTransferComp::GetUnboundDocuments(const QByteArrayList& documentIds, QByteArrayList& unboundIds) const
{
	unboundIds.clear();

	if (!m_databaseEngineCompPtr.IsValid() || !m_objectDelegateCompPtr.IsValid()){
		return false;
	}

	if (documentIds.isEmpty()){
		return true;
	}

	const QString query = QStringLiteral(R"(SELECT DISTINCT "EntityId" FROM %1 WHERE "EntityType" = '%2' AND "EntityId" IN (%3);)")
				.arg(
							GetBindingTableName(),
							GetEntityType(),
							imtdb::SqlValueList(documentIds));

	QSqlError sqlError;
	QSqlQuery sqlQuery = m_databaseEngineCompPtr->ExecSqlQuery(query.toUtf8(), &sqlError);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "Document transfer");

		return false;
	}

	QSet<QByteArray> boundIds;
	while (sqlQuery.next()){
		boundIds.insert(imtdb::VariantToByteArray(sqlQuery.value(0)));
	}

	for (const QByteArray& documentId : documentIds){
		if (!boundIds.contains(documentId)){
			unboundIds.append(documentId);
		}
	}

	return true;
}


bool CDocumentTenantTransferComp::TransferDocuments(
			const QByteArrayList& documentIds,
			const QByteArray& sourceTenantId,
			imtbase::TenantType sourceTenantType,
			const QByteArray& targetTenantId,
			imtbase::TenantType targetTenantType,
			const imtbase::IOperationContext* operationContextPtr)
{
	if (!m_databaseEngineCompPtr.IsValid() || !m_objectDelegateCompPtr.IsValid() || !m_collectionCompPtr.IsValid()){
		return false;
	}

	if (documentIds.isEmpty() || sourceTenantId.isEmpty() || targetTenantId.isEmpty()){
		return false;
	}

	// One statement: the documents move together or not at all
	const QString query = QStringLiteral(R"(UPDATE %1 SET "TenantId" = '%2', "TenantType" = %3 WHERE "EntityType" = '%4' AND "EntityId" IN (%5) AND "TenantId" = '%6' AND "TenantType" = %7;)")
				.arg(
							GetBindingTableName(),
							imtdb::SqlEncode(QString::fromUtf8(targetTenantId)),
							QString::number(static_cast<int>(targetTenantType)),
							GetEntityType(),
							imtdb::SqlValueList(documentIds),
							imtdb::SqlEncode(QString::fromUtf8(sourceTenantId)),
							QString::number(static_cast<int>(sourceTenantType)));
	const bool isSystemSpaceChanged = sourceTenantType == imtbase::TT_SYSTEM || targetTenantType == imtbase::TT_SYSTEM;

	return ExecBindingChange(query, documentIds, isSystemSpaceChanged, operationContextPtr);
}


bool CDocumentTenantTransferComp::BindDocuments(
			const QByteArrayList& documentIds,
			const QByteArray& targetTenantId,
			imtbase::TenantType targetTenantType,
			const imtbase::IOperationContext* operationContextPtr)
{
	if (!m_databaseEngineCompPtr.IsValid() || !m_objectDelegateCompPtr.IsValid() || !m_collectionCompPtr.IsValid()){
		return false;
	}

	if (documentIds.isEmpty() || targetTenantId.isEmpty()){
		return false;
	}

	// The author of a document without a space is not known
	const QString createdAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
	QStringList rows;
	for (const QByteArray& documentId : documentIds){
		rows.append(QStringLiteral(R"(SELECT '%1' AS "Id", '%2' AS "EntityId")")
					.arg(QUuid::createUuid().toString(QUuid::WithoutBraces), imtdb::SqlEncode(QString::fromUtf8(documentId))));
	}

	// One statement: the documents get their space together or not at all
	const QString query = QStringLiteral(R"(INSERT INTO %1 ("Id", "TenantId", "TenantType", "EntityType", "EntityId", "CreatedAt", "CreatedByUserId") SELECT newBindings."Id", '%2', %3, '%4', newBindings."EntityId", '%5', NULL FROM (%6) newBindings WHERE NOT EXISTS (SELECT 1 FROM %1 bindings WHERE bindings."EntityType" = '%4' AND bindings."EntityId" = newBindings."EntityId");)")
				.arg(
							GetBindingTableName(),
							imtdb::SqlEncode(QString::fromUtf8(targetTenantId)),
							QString::number(static_cast<int>(targetTenantType)),
							GetEntityType(),
							createdAt,
							rows.join(QStringLiteral(" UNION ALL ")));

	return ExecBindingChange(query, documentIds, targetTenantType == imtbase::TT_SYSTEM, operationContextPtr);
}


// private methods

bool CDocumentTenantTransferComp::ExecBindingChange(
			const QString& query,
			const QByteArrayList& documentIds,
			bool isSystemSpaceChanged,
			const imtbase::IOperationContext* operationContextPtr)
{
	// The lists of both spaces hold other documents now: they read themselves again
	imtbase::ICollectionInfo::MultiElementNotifierInfo notifierInfo;
	notifierInfo.elementIds = documentIds;

	istd::IChangeable::ChangeSet changeSet(istd::IChangeable::CF_ANY);
	changeSet.SetChangeInfo(imtbase::ICollectionInfo::CN_ALL_CHANGED, QVariant::fromValue(notifierInfo));
	if (isSystemSpaceChanged){
		changeSet.SetChangeInfo(CN_SYSTEM_DOCUMENTS, true);
	}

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

		SendErrorMessage(0, sqlError.text(), "Document transfer");

		return false;
	}

	return true;
}


QString CDocumentTenantTransferComp::GetBindingTableName() const
{
	if (m_tableSchemaAttrPtr.IsValid() && !(*m_tableSchemaAttrPtr).isEmpty()){
		return QStringLiteral(R"(%1."TenantEntityBindings")").arg(QString::fromUtf8(*m_tableSchemaAttrPtr));
	}

	return QStringLiteral(R"("TenantEntityBindings")");
}


QString CDocumentTenantTransferComp::GetEntityType() const
{
	return imtdb::SqlEncode(QString::fromUtf8(m_objectDelegateCompPtr->GetTableName()));
}


} // namespace imtauthdb


