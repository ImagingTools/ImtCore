// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CDocumentTenantTransferComp.h>


// Qt includes
#include <QtCore/QSet>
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

	// A document of more than one space cannot be told where it is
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

		DocumentOwner owner;
		owner.tenantId = tenantId;
		owner.tenantType = record.value(QStringLiteral("TenantType")).toInt() == imtbase::TT_USER
					? imtbase::TT_USER
					: imtbase::TT_ORGANIZATION;
		owner.createdByUserId = imtdb::VariantToByteArray(record.value(QStringLiteral("CreatedByUserId")));
		owners.insert(documentId, owner);
	}

	for (const QByteArray& documentId : std::as_const(ambiguousIds)){
		owners.remove(documentId);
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

	// The lists of both spaces hold other documents now: they read themselves again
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

		SendErrorMessage(0, sqlError.text(), "Document transfer");

		return false;
	}

	return true;
}


// private methods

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


