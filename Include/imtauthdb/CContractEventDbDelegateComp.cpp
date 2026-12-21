// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CContractEventDbDelegateComp.h>


// Qt includes
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlRecord>

// ImtCore includes
#include <imtdb/imtdb.h>


namespace imtauthdb
{


// protected methods

// reimplemented (imtauthdb::CSerializedObjectDbDelegateCompBase)

istd::IChangeableUniquePtr CContractEventDbDelegateComp::CreateDataObject() const
{
	istd::TUniqueInterfacePtr<imtauth::IContractEventInfo> objectPtr = m_dataFactoryCompPtr.CreateInstance();

	return objectPtr;
}


bool CContractEventDbDelegateComp::GetColumns(const istd::IChangeable& object, Columns& columns) const
{
	const imtauth::IContractEventInfo* eventPtr = dynamic_cast<const imtauth::IContractEventInfo*>(&object);
	if (eventPtr == nullptr){
		return false;
	}

	columns.append({QStringLiteral("ContractId"), IdLiteral(eventPtr->GetContractId())});
	columns.append({QStringLiteral("TenantId"), IdLiteral(eventPtr->GetTenantId())});
	columns.append({QStringLiteral("Type"), NumberLiteral(int(eventPtr->GetEventType()))});
	columns.append({QStringLiteral("Time"), TimeLiteral(eventPtr->GetTime())});
	columns.append({QStringLiteral("IsPrivate"), NumberLiteral(eventPtr->IsPrivate() ? 1 : 0)});
	columns.append({QStringLiteral("PeerTenantId"), IdLiteral(eventPtr->GetPeerTenantId())});
	columns.append({QStringLiteral("SubjectId"), IdLiteral(eventPtr->GetSubjectId())});

	return true;
}


// reimplemented (imtdb::CSqlDatabaseObjectDelegateCompBase)

bool CContractEventDbDelegateComp::CreateTableIfNeeded()
{
	if (!BaseClass::CreateTableIfNeeded()){
		return false;
	}

	return EnsureSelectionColumns();
}


// private methods

bool CContractEventDbDelegateComp::EnsureSelectionColumns()
{
	const bool autoCreateTable = m_autoCreateTableAttrPtr.IsValid() ? *m_autoCreateTableAttrPtr : false;
	if (!autoCreateTable || !m_databaseEngineCompPtr.IsValid()){
		return true;
	}

	const QString tableName = GetQuotedTableName();
	const QString plainTableName = QString::fromUtf8(*m_tableNameAttrPtr);

	if (!HasColumn(QStringLiteral("IsPrivate"))){
		// The columns and their values in one transaction: a fill that fails leaves no column, and the next start fills it again
		if (!m_databaseEngineCompPtr->BeginTransaction()){
			return false;
		}

		const auto cancel = [this](const QString& errorText){
			m_databaseEngineCompPtr->CancelTransaction();
			SendErrorMessage(0, QStringLiteral("The columns of the journal of the contracts could not be added: %1").arg(errorText));

			return false;
		};

		if (!imtdb::AddColumnIfMissing(*m_databaseEngineCompPtr, tableName, QStringLiteral("IsPrivate"), QStringLiteral("INTEGER"), QString())
					|| !imtdb::AddColumnIfMissing(*m_databaseEngineCompPtr, tableName, QStringLiteral("PeerTenantId"), QStringLiteral("TEXT"), QString())
					|| !imtdb::AddColumnIfMissing(*m_databaseEngineCompPtr, tableName, QStringLiteral("SubjectId"), QStringLiteral("TEXT"), QString())){
			return cancel(QStringLiteral("ALTER TABLE"));
		}

		// The stored records a page at a time, by their ID: a journal can have millions of them
		constexpr int s_pageSize = 500;
		QByteArray lastId;
		int recordCount = 0;
		for (;;){
			QStringList values;
			int rowCount = 0;
			{
				QSqlError error;
				QSqlQuery query = m_databaseEngineCompPtr->ExecSqlQuery(
							QStringLiteral(R"(SELECT "Id", "Data" FROM %1 WHERE "Id" > %2 ORDER BY "Id" LIMIT %3)")
										.arg(tableName, IdLiteral(lastId), QString::number(s_pageSize)).toUtf8(),
							&error);
				if (error.type() != QSqlError::NoError){
					return cancel(error.text());
				}

				while (query.next()){
					++rowCount;
					lastId = query.value(0).toByteArray();
					istd::IChangeableUniquePtr objectPtr = CreateObjectFromRecord(query.record(), nullptr);
					const auto* eventPtr = dynamic_cast<const imtauth::IContractEventInfo*>(objectPtr.GetPtr());

					// A record that cannot be read is kept private: it is shown to nobody else than before
					const bool isPrivate = eventPtr == nullptr || eventPtr->IsPrivate();
					values << QStringLiteral("(%1, %2, %3, %4)").arg(
								IdLiteral(lastId),
								NumberLiteral(isPrivate ? 1 : 0),
								IdLiteral(eventPtr != nullptr ? eventPtr->GetPeerTenantId() : QByteArray()),
								IdLiteral(eventPtr != nullptr ? eventPtr->GetSubjectId() : QByteArray()));
				}
			}

			// The page in one statement; the columns of VALUES are column1... in PostgreSQL and SQLite alike
			if (!values.isEmpty()){
				QSqlError error;
				m_databaseEngineCompPtr->ExecSqlQuery(
							QStringLiteral(
										R"(UPDATE %1 SET "IsPrivate" = v.column2, "PeerTenantId" = v.column3, "SubjectId" = v.column4 )"
										R"(FROM (VALUES %2) AS v WHERE %1."Id" = v.column1)")
										.arg(tableName, values.join(QStringLiteral(", ")))
										.toUtf8(),
							&error);
				if (error.type() != QSqlError::NoError){
					return cancel(error.text());
				}
			}

			recordCount += rowCount;
			if (rowCount < s_pageSize){
				break;
			}
		}

		if (!m_databaseEngineCompPtr->FinishTransaction()){
			return false;
		}

		if (recordCount > 0){
			SendInfoMessage(0, QStringLiteral("Filled the privacy of %1 stored records of the journal of the contracts").arg(recordCount));
		}
	}

	// A page is cut by the time, a record is looked for by its kind
	const QStringList indexes = {
				QStringLiteral(R"(CREATE INDEX IF NOT EXISTS "Idx%1ContractTime" ON %2 ("ContractId", "Time"))").arg(plainTableName, tableName),
				QStringLiteral(R"(CREATE INDEX IF NOT EXISTS "Idx%1ContractType" ON %2 ("ContractId", "Type", "SubjectId"))").arg(plainTableName, tableName)};
	for (const QString& index : indexes){
		QSqlError error;
		m_databaseEngineCompPtr->ExecSqlQuery(index.toUtf8(), &error);
		if (error.type() != QSqlError::NoError){
			SendErrorMessage(0, QStringLiteral("An index of the journal of the contracts could not be made: %1").arg(error.text()));

			return false;
		}
	}

	return true;
}


bool CContractEventDbDelegateComp::HasColumn(const QString& columnName) const
{
	const bool isSqlite = m_databaseEngineCompPtr->GetDatabaseDriverId().compare(QByteArrayLiteral("QSQLITE"), Qt::CaseInsensitive) == 0;
	const QString query = isSqlite
				? QStringLiteral("PRAGMA table_info(%1)").arg(GetQuotedTableName())
				: QStringLiteral("SELECT column_name AS name FROM information_schema.columns WHERE table_name = %1")
							.arg(TextLiteral(QString::fromUtf8(*m_tableNameAttrPtr)));

	QSqlError error;
	QSqlQuery columnsQuery = m_databaseEngineCompPtr->ExecSqlQuery(query.toUtf8(), &error);
	if (error.type() != QSqlError::NoError){
		return false;
	}

	while (columnsQuery.next()){
		if (columnsQuery.value(QStringLiteral("name")).toString() == columnName){
			return true;
		}
	}

	return false;
}


} // namespace imtauthdb


