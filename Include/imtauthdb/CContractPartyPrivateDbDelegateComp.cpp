// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CContractPartyPrivateDbDelegateComp.h>


// Qt includes
#include <QtCore/QSet>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlRecord>

// ImtCore includes
#include <imtauth/ContractState.h>
#include <imtdb/imtdb.h>


namespace imtauthdb
{


// protected methods

// reimplemented (imtauthdb::CSerializedObjectDbDelegateCompBase)

istd::IChangeableUniquePtr CContractPartyPrivateDbDelegateComp::CreateDataObject() const
{
	istd::TUniqueInterfacePtr<imtauth::IContractPartyPrivateInfo> objectPtr = m_dataFactoryCompPtr.CreateInstance();

	return objectPtr;
}


bool CContractPartyPrivateDbDelegateComp::GetColumns(const istd::IChangeable& object, Columns& columns) const
{
	const imtauth::IContractPartyPrivateInfo* privateInfoPtr = dynamic_cast<const imtauth::IContractPartyPrivateInfo*>(&object);
	if (privateInfoPtr == nullptr){
		return false;
	}

	columns.append({QStringLiteral("ContractId"), IdLiteral(privateInfoPtr->GetContractId())});
	columns.append({QStringLiteral("TenantId"), IdLiteral(privateInfoPtr->GetTenantId())});
	columns.append({QStringLiteral("UpdatedAt"), TimeLiteral(privateInfoPtr->GetUpdatedAt())});

	return true;
}


QString CContractPartyPrivateDbDelegateComp::CreateDependentStatements(const QByteArray& objectId, const istd::IChangeable* objectPtr) const
{
	const QString groupsTableName = QString::fromUtf8(*m_receivedGroupsTableNameAttrPtr);
	QString retVal = QStringLiteral(R"(DELETE FROM "%1" WHERE "RecordId" = %2;)").arg(groupsTableName, IdLiteral(objectId));

	const imtauth::IContractPartyPrivateInfo* privateInfoPtr = dynamic_cast<const imtauth::IContractPartyPrivateInfo*>(objectPtr);
	if (privateInfoPtr == nullptr){
		return retVal;
	}

	const QString recordId = IdLiteral(objectId);
	const QString contractId = IdLiteral(privateInfoPtr->GetContractId());
	const QString tenantId = IdLiteral(privateInfoPtr->GetTenantId());
	QStringList rows;
	auto appendRows = [&](const QByteArray& allocationId, const QByteArrayList& groupIds){
		QSet<QByteArray> addedIds;
		for (const QByteArray& groupId : groupIds){
			if (!groupId.isEmpty() && !addedIds.contains(groupId)){
				addedIds.insert(groupId);
				rows << QStringLiteral("(%1, %2, %3, %4, %5)").arg(recordId, contractId, tenantId, IdLiteral(allocationId), IdLiteral(groupId));
			}
		}

		// A choice of no group gives nobody anything: it still hides the choice made for the whole contract
		if (addedIds.isEmpty()){
			rows << QStringLiteral("(%1, %2, %3, %4, %5)").arg(recordId, contractId, tenantId, IdLiteral(allocationId), IdLiteral(QByteArray()));
		}
	};

	for (const imtauth::IContractPartyPrivateInfo::AllocationGroups& entry : privateInfoPtr->GetAllocationGroups()){
		if (!entry.allocationId.isEmpty()){
			appendRows(entry.allocationId, entry.groupIds);
		}
	}

	// The record of the organization holds the groups of every contract that does not choose its own
	if (privateInfoPtr->IsReceivedGroupsChosen() || imtauth::IsOrganizationRecordId(privateInfoPtr->GetContractId())){
		appendRows(QByteArray(), privateInfoPtr->GetReceivedGroupIds());
	}

	if (!rows.isEmpty()){
		retVal += QStringLiteral(R"(INSERT INTO "%1" ("RecordId", "ContractId", "TenantId", "AllocationId", "GroupId") VALUES %2;)")
					.arg(groupsTableName, rows.join(QStringLiteral(", ")));
	}

	return retVal;
}


// reimplemented (imtdb::CSqlDatabaseObjectDelegateCompBase)

bool CContractPartyPrivateDbDelegateComp::CreateTableIfNeeded()
{
	if (!BaseClass::CreateTableIfNeeded()){
		return false;
	}

	return EnsureReceivedGroupsTable();
}


// private methods

bool CContractPartyPrivateDbDelegateComp::EnsureReceivedGroupsTable()
{
	const bool autoCreateTable = m_autoCreateTableAttrPtr.IsValid() ? *m_autoCreateTableAttrPtr : false;
	if (!autoCreateTable || !m_databaseEngineCompPtr.IsValid()){
		return true;
	}

	const QString groupsTableName = QString::fromUtf8(*m_receivedGroupsTableNameAttrPtr);
	if (TableExists(groupsTableName)){
		return true;
	}

	// One transaction with the new table: a fill that fails leaves no table, and the next start fills it again
	if (!m_databaseEngineCompPtr->BeginTransaction()){
		return false;
	}

	QStringList statements = {
				QStringLiteral(
							R"(CREATE TABLE IF NOT EXISTS "%1" ("RecordId" TEXT NOT NULL, "ContractId" TEXT NOT NULL, "TenantId" TEXT NOT NULL, )"
							R"("AllocationId" TEXT NOT NULL, "GroupId" TEXT NOT NULL, PRIMARY KEY ("ContractId", "TenantId", "AllocationId", "GroupId")))")
							.arg(groupsTableName),
				QStringLiteral(R"(CREATE INDEX IF NOT EXISTS "Idx%1RecordId" ON "%1" ("RecordId"))").arg(groupsTableName)};

	// The records stored before the table, a page at a time
	constexpr int s_pageSize = 500;
	int recordCount = 0;
	for (int offset = 0; ; offset += s_pageSize){
		int rowCount = 0;
		{
			QSqlError error;
			QSqlQuery query = m_databaseEngineCompPtr->ExecSqlQuery(
						QStringLiteral(R"(SELECT "Id", "Data" FROM %1 ORDER BY "Id" LIMIT %2 OFFSET %3)")
									.arg(GetQuotedTableName(), QString::number(s_pageSize), QString::number(offset)).toUtf8(),
						&error);
			if (error.type() != QSqlError::NoError){
				m_databaseEngineCompPtr->CancelTransaction();
				SendErrorMessage(0, QStringLiteral("The records of the parties could not be read to index their groups: %1").arg(error.text()));

				return false;
			}

			while (query.next()){
				++rowCount;
				const QByteArray recordId = query.value(0).toByteArray();
				istd::IChangeableUniquePtr objectPtr = CreateObjectFromRecord(query.record(), nullptr);
				if (dynamic_cast<const imtauth::IContractPartyPrivateInfo*>(objectPtr.GetPtr()) == nullptr){
					SendWarningMessage(0, QStringLiteral("The record '%1' could not be read; its groups are not indexed").arg(QString::fromUtf8(recordId)));

					continue;
				}

				statements += imtdb::SplitSqlStatements(CreateDependentStatements(recordId, objectPtr.GetPtr()));
				++recordCount;
			}
		}

		if (rowCount < s_pageSize){
			break;
		}
	}

	for (QString& statement : statements){
		statement = statement.trimmed();
		if (statement.isEmpty()){
			continue;
		}

		QSqlError error;
		m_databaseEngineCompPtr->ExecSqlQuery(statement.replace('\b', ';').toUtf8(), &error);
		if (error.type() != QSqlError::NoError){
			m_databaseEngineCompPtr->CancelTransaction();
			SendErrorMessage(0, QStringLiteral("The groups of the records of the parties could not be indexed: %1").arg(error.text()));

			return false;
		}
	}

	if (!m_databaseEngineCompPtr->FinishTransaction()){
		return false;
	}

	if (recordCount > 0){
		SendInfoMessage(0, QStringLiteral("Indexed the received groups of %1 stored records").arg(recordCount));
	}

	return true;
}


} // namespace imtauthdb


