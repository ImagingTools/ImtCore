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


static QString CreateConflictCondition(
			const QString& qualifiedTable,
			const QString& quotedKey,
			const QString& tableName,
			const QString& identifierField,
			const QString& tenantBindingsTable,
			bool isSqlite)
{
	QString condition = QStringLiteral(R"(
		SELECT 1 FROM %1 AS candidate
		WHERE candidate."State" = 'Active' AND candidate.%2 = current_row.%2
		  AND candidate."DocumentId" <> current_row."DocumentId"
	)").arg(qualifiedTable, quotedKey);
	if (identifierField == QStringLiteral("RoleId")){
		condition += isSqlite
				? QStringLiteral(R"( AND json_extract(candidate."Document", '$.ProductId') = json_extract(current_row."Document", '$.ProductId'))")
				: QStringLiteral(R"( AND candidate."Document"->>'ProductId' = current_row."Document"->>'ProductId')");
	}
	if (!tenantBindingsTable.isEmpty()){
		// Historically, roles can have more than one explicit binding. A collision
		// matters if the two roles share an owner or both belong to no organization.
		const QString owners = QStringLiteral(R"(SELECT "TenantId" FROM %1 WHERE "EntityType" = '%2'
			AND "TenantId" <> '' AND "EntityId" = CAST(row_alias."DocumentId" AS TEXT))")
				.arg(tenantBindingsTable, imtdb::SqlEncode(tableName));
		QString candidateOwners = owners;
		candidateOwners.replace(QStringLiteral("row_alias."), QStringLiteral("candidate."));
		QString currentOwners = owners;
		currentOwners.replace(QStringLiteral("row_alias."), QStringLiteral("current_row."));
		condition += QStringLiteral(" AND (EXISTS (%1 INTERSECT %2) OR (NOT EXISTS (%1) AND NOT EXISTS (%2)))")
				.arg(candidateOwners, currentOwners);
	}

	return condition;
}


static bool EnsureWriteGuard(
			const imtdb::IDatabaseEngine& databaseEngine,
			const QString& schemaPrefix,
			const QString& qualifiedTable,
			const QString& quotedTable,
			const QString& tableName,
			const QString& quotedKey,
			const QString& conflictCondition,
			bool isSqlite,
			QString& errorMessage)
{
	const QString name = tableName + QStringLiteral("_IdentifierGuard");
	const QString quotedName = imtdb::QuoteIdentifier(name);
	QString conflict = conflictCondition;
	conflict.replace(QStringLiteral("current_row."), QStringLiteral("NEW."));
	const QString activeKey = QStringLiteral(R"(NEW."State" = 'Active' AND NEW.%1 IS NOT NULL AND NEW.%1 <> '')").arg(quotedKey);
	if (isSqlite){
		const QString trigger = QStringLiteral(R"(
			CREATE TRIGGER IF NOT EXISTS %1 AFTER %2 ON %3
			WHEN %4 AND EXISTS (%5)
			BEGIN SELECT RAISE(ABORT, 'Identifier already exists'); END
		)");
		return Execute(databaseEngine, trigger.arg(schemaPrefix + quotedName, QStringLiteral("INSERT"), quotedTable, activeKey, conflict), errorMessage)
				&& Execute(databaseEngine, trigger.arg(
							schemaPrefix + imtdb::QuoteIdentifier(name + QStringLiteral("_Update")),
							QStringLiteral("UPDATE OF \"State\", ") + quotedKey, quotedTable, activeKey, conflict), errorMessage);
	}

	// Updating one row serializes the existence check across connections. A
	// concurrent writer with an older repeatable-read snapshot must retry.
	const QString guardTable = schemaPrefix + imtdb::QuoteIdentifier(name + QStringLiteral("_Lock"));
	const QString function = schemaPrefix + quotedName;
	if (!Execute(databaseEngine, QStringLiteral(R"(CREATE TABLE IF NOT EXISTS %1 ("Lock" BOOLEAN PRIMARY KEY CHECK ("Lock")))").arg(guardTable), errorMessage)
			|| !Execute(databaseEngine, QStringLiteral(R"(INSERT INTO %1 VALUES (TRUE) ON CONFLICT DO NOTHING)").arg(guardTable), errorMessage)
			|| !Execute(databaseEngine, QStringLiteral(R"(
				CREATE OR REPLACE FUNCTION %1() RETURNS trigger LANGUAGE plpgsql AS $guard$
				BEGIN
					IF %2 THEN
						UPDATE %3 SET "Lock" = TRUE WHERE "Lock";
						IF NOT FOUND THEN
							RAISE EXCEPTION 'Identifier guard is unavailable';
						END IF;
						IF EXISTS (%4) THEN
							RAISE EXCEPTION 'Identifier already exists' USING ERRCODE = '23505';
						END IF;
					END IF;
					RETURN NEW;
				END;
				$guard$
			)").arg(function, activeKey, guardTable, conflict), errorMessage)){
		return false;
	}

	return Execute(databaseEngine, QStringLiteral("DROP TRIGGER IF EXISTS %1 ON %2").arg(quotedName, qualifiedTable), errorMessage)
			&& Execute(databaseEngine, QStringLiteral(R"(
				CREATE TRIGGER %1 AFTER INSERT OR UPDATE OF "State", %2 ON %3 FOR EACH ROW EXECUTE FUNCTION %4()
			)").arg(quotedName, quotedKey, qualifiedTable, function), errorMessage);
}


bool EnsureKeyColumn(
			const imtdb::IDatabaseEngine& databaseEngine,
			const QByteArray& tableSchema,
			const QByteArray& tableName,
			bool isSqlite,
			const QString& keyColumn,
			const QString& identifierField,
			QString& errorMessage,
			QStringList& warnings,
			const QString& tenantBindingsTable,
			bool isWriteGuarded)
{
	const bool isPostgres = databaseEngine.GetDatabaseDriverId().compare("QPSQL", Qt::CaseInsensitive) == 0;
	const QString schemaPrefix = tableSchema.isEmpty()
			? (isPostgres ? QStringLiteral("public.") : QString())
			: imtdb::QuoteIdentifier(QString::fromUtf8(tableSchema)) + ".";
	const QString name = QString::fromUtf8(tableName);
	const QString quotedTable = imtdb::QuoteIdentifier(name);
	const QString qualifiedTable = schemaPrefix + quotedTable;
	const QString quotedKeyColumn = imtdb::QuoteIdentifier(keyColumn);

	// SQLite names an index with the schema and its table without it; PostgreSQL creates the index in the table's schema
	const QString quotedIndex = imtdb::QuoteIdentifier(QString::fromUtf8(tableName) + "_" + keyColumn);
	const QString indexName = isSqlite ? schemaPrefix + quotedIndex : quotedIndex;
	const QString indexTable = isSqlite ? quotedTable : qualifiedTable;

	QSqlError error;
	bool isForeign = false;
	if (isPostgres){
		QSqlQuery relation = databaseEngine.ExecSqlQuery(QStringLiteral(
					"SELECT relkind FROM pg_catalog.pg_class WHERE oid = pg_catalog.to_regclass('%1')")
						.arg(imtdb::SqlEncode(qualifiedTable)).toUtf8(), &error);
		if (error.type() != QSqlError::NoError || !relation.next()){
			errorMessage = QStringLiteral("Cannot determine the identifier table type");
			return false;
		}

		isForeign = relation.value(0).toString() == QStringLiteral("f");
		relation.finish();
		if (!isForeign && !Execute(databaseEngine, QStringLiteral("LOCK TABLE %1 IN SHARE ROW EXCLUSIVE MODE").arg(qualifiedTable), errorMessage)){
			return false;
		}
	}

	QSqlQuery columns = databaseEngine.ExecSqlQuery(QStringLiteral("SELECT * FROM %1 LIMIT 0").arg(qualifiedTable).toUtf8(), &error);
	if (error.type() != QSqlError::NoError || !columns.isActive()){
		errorMessage = error.text();

		return false;
	}

	const bool hasKeyColumn = columns.record().contains(keyColumn);
	columns.finish();

	if (isForeign){
		// The index, guard and backfill belong to the owning server. An existing
		// postgres_fdw import needs only its local column definition refreshed.
		if (!hasKeyColumn && !Execute(databaseEngine, QStringLiteral("ALTER FOREIGN TABLE %1 ADD COLUMN IF NOT EXISTS %2 VARCHAR")
					.arg(qualifiedTable, quotedKeyColumn), errorMessage)){
			return false;
		}

		return Execute(databaseEngine, QStringLiteral("SELECT %1 FROM %2 LIMIT 1").arg(quotedKeyColumn, qualifiedTable), errorMessage);
	}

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
			const QString rowId = imtdb::VariantToByteArray(rows.value(0));
			const QJsonDocument document = QJsonDocument::fromJson(rows.value(1).toString().toUtf8());
			if (!document.isObject()){
				warnings << QStringLiteral("The document of the row '%1' in %2 cannot be read; it gets no %3").arg(rowId, qualifiedTable, keyColumn);

				continue;
			}

			const QByteArray identifier = document.object().value(identifierField).toString().toUtf8();
			rowKeys << qMakePair(rowId, imtauth::UserIdentifiers::CreateIdentifierKey(identifier));
		}
		if (rows.lastError().type() != QSqlError::NoError){
			errorMessage = rows.lastError().text();
			return false;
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

	const QString conflict = CreateConflictCondition(qualifiedTable, quotedKeyColumn, name, identifierField, tenantBindingsTable, isSqlite);
	if (isWriteGuarded && (isSqlite || isPostgres) && !EnsureWriteGuard(
				databaseEngine, schemaPrefix, qualifiedTable, quotedTable, name, quotedKeyColumn, conflict, isSqlite, errorMessage)){
		return false;
	}

	// Report them by number only: the identifiers themselves are personal data.
	QSqlQuery duplicates = databaseEngine.ExecSqlQuery(
				QStringLiteral(R"(SELECT COUNT(DISTINCT current_row.%2) FROM %1 AS current_row
					WHERE current_row."State" = 'Active' AND current_row.%2 <> '' AND EXISTS (%3))")
						.arg(qualifiedTable, quotedKeyColumn, conflict).toUtf8(), &error);
	if (error.type() != QSqlError::NoError || !duplicates.next()){
		errorMessage = error.text();
		return false;
	}

	const int duplicateCount = duplicates.value(0).toInt();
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
