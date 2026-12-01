// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/IdentifierKeyColumn.h>


// Qt includes
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QList>
#include <QtCore/QPair>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlRecord>

// ImtCore includes
#include <imtauth/UserIdentifiers.h>
#include <imtdb/imtdb.h>


namespace imtauthdb
{


namespace IdentifierKeyColumn
{


static bool Execute(const imtdb::IDatabaseEngine& databaseEngine, const QString& query, QString& errorMessage)
{
	QSqlError error;
	QSqlQuery result = databaseEngine.ExecSqlQuery(query.toUtf8(), &error);
	if (error.type() != QSqlError::NoError){
		errorMessage = error.text();

		return false;
	}

	return true;
}


bool EnsureKeyColumn(
			const imtdb::IDatabaseEngine& databaseEngine,
			const QByteArray& tableSchema,
			const QByteArray& tableName,
			bool isSqlite,
			const QString& keyColumn,
			const QString& identifierField,
			QString& errorMessage,
			QStringList& warnings)
{
	const QString schemaPrefix = tableSchema.isEmpty() ? QString() : imtdb::QuoteIdentifier(QString::fromUtf8(tableSchema)) + ".";
	const QString quotedTable = imtdb::QuoteIdentifier(QString::fromUtf8(tableName));
	const QString qualifiedTable = schemaPrefix + quotedTable;
	const QString quotedKeyColumn = imtdb::QuoteIdentifier(keyColumn);

	// SQLite names an index with the schema and its table without it; PostgreSQL creates the index in the table's schema
	const QString quotedIndex = imtdb::QuoteIdentifier(QString::fromUtf8(tableName) + "_" + keyColumn);
	const QString indexName = isSqlite ? schemaPrefix + quotedIndex : quotedIndex;
	const QString indexTable = isSqlite ? quotedTable : qualifiedTable;

	QSqlError error;
	QSqlQuery columns = databaseEngine.ExecSqlQuery(QStringLiteral("SELECT * FROM %1 LIMIT 0").arg(qualifiedTable).toUtf8(), &error);
	if (error.type() != QSqlError::NoError || !columns.isActive()){
		errorMessage = error.text();

		return false;
	}

	const bool hasKeyColumn = columns.record().contains(keyColumn);
	columns.finish();

	if (!hasKeyColumn && !Execute(databaseEngine, QStringLiteral("ALTER TABLE %1 ADD COLUMN %2 VARCHAR").arg(qualifiedTable, quotedKeyColumn), errorMessage)){
		return false;
	}

	// The rows without a key: revisions written before the column existed
	QList<QPair<QString, QString>> rowKeys;
	{
		QSqlQuery rows = databaseEngine.ExecSqlQuery(
					QStringLiteral("SELECT \"Id\", \"Document\" FROM %1 WHERE %2 IS NULL").arg(qualifiedTable, quotedKeyColumn).toUtf8(),
					&error);
		if (error.type() != QSqlError::NoError){
			errorMessage = error.text();

			return false;
		}

		while (rows.next()){
			const QString rowId = rows.value(0).toString();
			const QJsonDocument document = QJsonDocument::fromJson(rows.value(1).toString().toUtf8());
			if (!document.isObject()){
				warnings << QStringLiteral("The document of the row '%1' in %2 cannot be read; it gets no %3").arg(rowId, qualifiedTable, keyColumn);

				continue;
			}

			const QByteArray identifier = document.object().value(identifierField).toString().toUtf8();
			rowKeys << qMakePair(rowId, imtauth::UserIdentifiers::CreateIdentifierKey(identifier));
		}
	}

	for (const QPair<QString, QString>& rowKey : rowKeys){
		const QString query = QStringLiteral("UPDATE %1 SET %2 = '%3' WHERE \"Id\" = '%4'")
					.arg(qualifiedTable, quotedKeyColumn, imtdb::SqlEncode(rowKey.second), imtdb::SqlEncode(rowKey.first));
		if (!Execute(databaseEngine, query, errorMessage)){
			return false;
		}
	}

	// Not unique: identifiers given before the check may still differ only in case, and an administrator resolves them
	if (!Execute(
				databaseEngine,
				QStringLiteral("CREATE INDEX IF NOT EXISTS %1 ON %2 (%3, \"State\")").arg(indexName, indexTable, quotedKeyColumn),
				errorMessage)){
		return false;
	}

	// Report them by number only: the identifiers themselves are personal data
	QSqlQuery duplicates = databaseEngine.ExecSqlQuery(
				QStringLiteral("SELECT COUNT(*) FROM (SELECT %2 FROM %1 WHERE \"State\" = 'Active' GROUP BY %2 HAVING COUNT(DISTINCT \"DocumentId\") > 1) duplicates")
							.arg(qualifiedTable, quotedKeyColumn).toUtf8(),
				&error);
	if (error.type() != QSqlError::NoError){
		errorMessage = error.text();

		return false;
	}

	const int duplicateCount = duplicates.next() ? duplicates.value(0).toInt() : 0;
	if (duplicateCount > 0){
		warnings << QStringLiteral("%1 identifiers in %2 belong to more than one entry when the case is ignored; rename them so each names one entry")
					.arg(duplicateCount).arg(qualifiedTable);
	}

	return true;
}


QString GetColumnSql(const QString& keyColumn, const QString& tableAlias)
{
	const QString quotedKeyColumn = imtdb::QuoteIdentifier(keyColumn);

	return tableAlias.isEmpty() ? quotedKeyColumn : tableAlias + "." + quotedKeyColumn;
}


} // namespace IdentifierKeyColumn


} // namespace imtauthdb


