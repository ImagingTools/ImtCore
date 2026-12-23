// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdb/DocumentTableIndexes.h>


// Qt includes
#include <QtCore/QCryptographicHash>
#include <QtCore/QRegularExpression>
#include <QtSql/QSqlQuery>

// ImtCore includes
#include <imtdb/imtdb.h>


namespace imtdb
{


namespace DocumentTableIndexes
{


// PostgreSQL keeps identifiers up to NAMEDATALEN - 1 bytes and cuts longer ones
constexpr int s_maxPostgresIdentifierLength	= 63;
constexpr int s_indexNameHashLength			= 12;


/**
	A name that PostgreSQL keeps as it is: cut, a long name could become the name of the table itself, which shares the
	namespace of the indexes. A name that is too long is replaced by the start of the table name and a hash of the name.
*/
static QString GetIndexName(const QString& tableName, const QString& suffix)
{
	const QString indexName = tableName + suffix;
	const QByteArray indexNameUtf8 = indexName.toUtf8();
	if (indexNameUtf8.size() <= s_maxPostgresIdentifierLength){
		return indexName;
	}

	const QString hash = QString::fromLatin1(
				QCryptographicHash::hash(indexNameUtf8, QCryptographicHash::Sha1).toHex().left(s_indexNameHashLength));
	constexpr int maxPrefixLength = s_maxPostgresIdentifierLength - s_indexNameHashLength - 1;

	QString prefix = tableName;
	while (prefix.toUtf8().size() > maxPrefixLength || (!prefix.isEmpty() && prefix.back().isHighSurrogate())){
		prefix.chop(1);
	}

	return prefix + QChar('_') + hash;
}


static QString GetRevisionExpression(bool isSqlite)
{
	return isSqlite
				? QStringLiteral(R"(CAST(json_extract("RevisionInfo", '$.RevisionNumber') AS INTEGER))")
				: QStringLiteral(R"((("RevisionInfo"->>'RevisionNumber')::int))");
}


static bool Execute(const IDatabaseEngine& databaseEngine, const QString& query, QString& errorMessage, int* affectedRowsPtr = nullptr)
{
	QSqlError error;
	QSqlQuery sqlQuery = databaseEngine.ExecSqlQuery(query.toUtf8(), &error);
	if (error.type() != QSqlError::NoError){
		errorMessage = error.text();

		return false;
	}

	if (affectedRowsPtr != nullptr){
		*affectedRowsPtr = qMax(0, sqlQuery.numRowsAffected());
	}

	return true;
}


static bool IndexExists(
			const IDatabaseEngine& databaseEngine,
			const QString& schemaName,
			const QString& indexName,
			bool isSqlite,
			bool& exists,
			QString& errorMessage)
{
	const QString query = isSqlite
				? QStringLiteral("SELECT 1 FROM sqlite_master WHERE type = 'index' AND name = '%1'")
							.arg(SqlEncode(indexName))
				: QStringLiteral("SELECT 1 FROM pg_indexes WHERE schemaname = '%1' AND indexname = '%2'")
							.arg(SqlEncode(schemaName), SqlEncode(indexName));

	QSqlError error;
	QSqlQuery sqlQuery = databaseEngine.ExecSqlQuery(query.toUtf8(), &error);
	if (error.type() != QSqlError::NoError){
		errorMessage = error.text();

		return false;
	}

	exists = sqlQuery.next();

	return true;
}


/**
	Only a plain table can carry an index: a view or a foreign table (postgres_fdw) is indexed where its rows are stored.
	\a hasState tells on PostgreSQL whether the table has the column "State", on SQLite it is always set.
*/
static bool IsPlainTable(
			const IDatabaseEngine& databaseEngine,
			const QString& schemaName,
			const QString& tableName,
			bool isSqlite,
			bool& isPlainTable,
			bool& hasState,
			QString& errorMessage)
{
	const QString query = isSqlite
				? QStringLiteral("SELECT 1 FROM sqlite_master WHERE type = 'table' AND name = '%1'")
							.arg(SqlEncode(tableName))
				: QStringLiteral(R"(SELECT EXISTS (SELECT 1 FROM pg_attribute WHERE attrelid = c.oid AND attname = 'State' AND NOT attisdropped)
							FROM pg_class AS c JOIN pg_namespace AS n ON n.oid = c.relnamespace
							WHERE n.nspname = '%1' AND c.relname = '%2' AND c.relkind IN ('r', 'p'))")
							.arg(SqlEncode(schemaName), SqlEncode(tableName));

	QSqlError error;
	QSqlQuery sqlQuery = databaseEngine.ExecSqlQuery(query.toUtf8(), &error);
	if (error.type() != QSqlError::NoError){
		errorMessage = error.text();

		return false;
	}

	isPlainTable = sqlQuery.next();
	hasState = isPlainTable && (isSqlite || sqlQuery.value(0).toBool());

	return true;
}


/**
	Repairs the rows with \a repairQuery and creates the index with \a createQuery in one transaction. On PostgreSQL the
	table is locked against writes meanwhile, so no new violating row comes between the two.
*/
static bool CreateIndex(
			const IDatabaseEngine& databaseEngine,
			const QString& qualifiedTable,
			bool isSqlite,
			const QString& repairQuery,
			const QString& createQuery,
			int& repairedRows,
			QString& errorMessage)
{
	// A migration can instantiate the delegate before it has converted the old table.
	// PostgreSQL accepts a second BEGIN but COMMIT or ROLLBACK would end the migration.
	const bool isNested = databaseEngine.IsTransactionActive();
	if (isNested){
		if (!Execute(databaseEngine, QStringLiteral("SAVEPOINT imtdb_document_index"), errorMessage)){
			return false;
		}
	}
	else if (!databaseEngine.BeginTransaction()){
		errorMessage = QStringLiteral("The transaction could not be started");

		return false;
	}

	const bool isDone =
				(isSqlite || Execute(databaseEngine, QStringLiteral("LOCK TABLE %1 IN SHARE ROW EXCLUSIVE MODE").arg(qualifiedTable), errorMessage))
				&& Execute(databaseEngine, repairQuery, errorMessage, &repairedRows)
				&& Execute(databaseEngine, createQuery, errorMessage);
	if (isNested){
		if (isDone && Execute(databaseEngine, QStringLiteral("RELEASE SAVEPOINT imtdb_document_index"), errorMessage)){
			return true;
		}

		if (Execute(databaseEngine, QStringLiteral("ROLLBACK TO SAVEPOINT imtdb_document_index"), errorMessage)){
			Execute(databaseEngine, QStringLiteral("RELEASE SAVEPOINT imtdb_document_index"), errorMessage);
		}
	}
	else{
		if (isDone){
			if (databaseEngine.FinishTransaction()){
				return true;
			}

			errorMessage = QStringLiteral("The transaction could not be committed");
		}

		databaseEngine.CancelTransaction();
	}

	repairedRows = 0;

	return false;
}


// public functions

QString GetRevisionIndexName(const QString& tableName)
{
	return GetIndexName(tableName, QStringLiteral("DocumentRevisionUniqueIndex"));
}


QString GetActiveIndexName(const QString& tableName)
{
	return GetIndexName(tableName, QStringLiteral("ActiveDocumentUniqueIndex"));
}


bool EnsureIndexes(
			const IDatabaseEngine& databaseEngine,
			const QByteArray& tableSchema,
			const QString& tableName,
			bool isSqlite,
			EnsureResult& result,
			QString& errorMessage)
{
	const QString schemaName = tableSchema.isEmpty() ? QStringLiteral("public") : QString::fromUtf8(tableSchema);
	const QString qualifiedTable = isSqlite
				? QuoteIdentifier(tableName)
				: QStringLiteral("%1.%2").arg(QuoteIdentifier(schemaName), QuoteIdentifier(tableName));
	const QString revisionExpression = GetRevisionExpression(isSqlite);

	bool isPlainTable = false;
	bool hasState = false;
	if (!IsPlainTable(databaseEngine, schemaName, tableName, isSqlite, isPlainTable, hasState, errorMessage)){
		return false;
	}

	if (!isPlainTable){
		return true;
	}

	// A converter may request its delegate while the old table still has IsActive instead of State
	if (!hasState && databaseEngine.IsTransactionActive()){
		result.isConversionPending = true;

		return true;
	}

	// Several current rows of a document go first: the revision index keeps the current one of equal revisions.
	// Active and Disabled rows are current; a deleted document with two of them could not be restored.
	const QString activeIndexName = GetActiveIndexName(tableName);
	bool exists = false;
	if (!IndexExists(databaseEngine, schemaName, activeIndexName, isSqlite, exists, errorMessage)){
		return false;
	}

	if (!exists){
		const QString repairQuery = QStringLiteral(R"(
					UPDATE %1 SET "State" = 'InActive' WHERE "Id" IN (
						SELECT "Id" FROM (
							SELECT "Id", ROW_NUMBER() OVER (
								PARTITION BY "DocumentId"
								ORDER BY %2 DESC NULLS LAST, "TimeStamp" DESC, "Id" DESC) AS "RowNumber"
							FROM %1
							WHERE "State" IN ('Active', 'Disabled')) AS ranked
						WHERE "RowNumber" > 1))")
					.arg(qualifiedTable, revisionExpression);
		const QString createQuery = QStringLiteral(R"(CREATE UNIQUE INDEX IF NOT EXISTS %1 ON %2 ("DocumentId") WHERE "State" = 'Active')")
					.arg(QuoteIdentifier(activeIndexName), qualifiedTable);

		int repairedRows = 0;
		if (!CreateIndex(databaseEngine, qualifiedTable, isSqlite, repairQuery, createQuery, repairedRows, errorMessage)){
			return false;
		}

		result.createdIndexes << activeIndexName;
		result.deactivatedRows += repairedRows;
	}

	const QString revisionIndexName = GetRevisionIndexName(tableName);
	if (!IndexExists(databaseEngine, schemaName, revisionIndexName, isSqlite, exists, errorMessage)){
		return false;
	}

	if (!exists){
		// The current row (Active or Disabled) stays, otherwise the newest
		const QString repairQuery = QStringLiteral(R"(
					DELETE FROM %1 WHERE "Id" IN (
						SELECT "Id" FROM (
							SELECT "Id", ROW_NUMBER() OVER (
								PARTITION BY "DocumentId", %2
								ORDER BY ("State" <> 'InActive') DESC NULLS LAST, "TimeStamp" DESC, "Id" DESC) AS "RowNumber"
							FROM %1
							WHERE %2 IS NOT NULL) AS ranked
						WHERE "RowNumber" > 1))")
					.arg(qualifiedTable, revisionExpression);
		const QString createQuery = QStringLiteral(R"(CREATE UNIQUE INDEX IF NOT EXISTS %1 ON %2 ("DocumentId", %3))")
					.arg(QuoteIdentifier(revisionIndexName), qualifiedTable, revisionExpression);

		int repairedRows = 0;
		if (!CreateIndex(databaseEngine, qualifiedTable, isSqlite, repairQuery, createQuery, repairedRows, errorMessage)){
			return false;
		}

		result.createdIndexes << revisionIndexName;
		result.removedRows += repairedRows;
	}

	return true;
}


bool IsWriteConflict(const QSqlError& error, const QString& tableName)
{
	if (error.type() == QSqlError::NoError){
		return false;
	}

	// The constraint is named in quotes in the message whatever its language
	const QString text = error.databaseText();
	const bool isSqlite = text.contains(QStringLiteral("UNIQUE constraint failed"));
	if (!isSqlite && error.nativeErrorCode() != QStringLiteral("23505")){
		return false;
	}

	const QChar quote = isSqlite ? QChar('\'') : QChar('"');
	for (const QString& indexName : {GetActiveIndexName(tableName), GetRevisionIndexName(tableName)}){
		if (text.contains(quote + indexName + quote)){
			return true;
		}
	}

	// SQLite names the columns of an index without expressions instead of the index
	return isSqlite && text.endsWith(QStringLiteral(": %1.DocumentId").arg(tableName));
}

QString GetWriteConflictTable(const QSqlError& error, const QString& sqlQuery)
{
	static const QRegularExpression tableExpression(
				QStringLiteral(R"sql(^\s*(?:(?:--[^\r\n]*(?:\r\n|[\r\n]|$)|/\*[\s\S]*?\*/)\s*)*(?:INSERT\s+INTO|UPDATE)\s+(?:(?:"(?:[^"]|"")*"|[^\s."]+)\s*\.\s*)?(?:"((?:[^"]|"")+)"|([^\s(]+)))sql"),
				QRegularExpression::CaseInsensitiveOption);

	for (const QString& statement : SplitSqlStatements(sqlQuery)){
		const QRegularExpressionMatch match = tableExpression.match(statement);
		if (!match.hasMatch()){
			continue;
		}

		QString tableName = match.captured(1);
		if (tableName.isEmpty()){
			tableName = match.captured(2);
		}
		else{
			tableName.replace(QStringLiteral("\"\""), QStringLiteral("\""));
		}

		if (IsWriteConflict(error, tableName)){
			return tableName;
		}
	}

	return QString();
}


} // namespace DocumentTableIndexes


} // namespace imtdb


