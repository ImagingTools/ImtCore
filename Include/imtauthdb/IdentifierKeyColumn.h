// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QString>

// ImtCore includes
#include <imtdb/IDatabaseEngine.h>


namespace imtauthdb
{


/**
	Column of a document table with the key of an identifier (imtauth::UserIdentifiers::CreateIdentifierKey), so an
	identifier is found without regard to case by an exact comparison (IEC 62443-4-2 CR 1.4). Logins of users: LoginKey,
	role IDs: RoleIdKey. Every revision written gets its key; the revisions written before the column existed get it
	when the table is opened.
*/
namespace IdentifierKeyColumn
{


/**
	Within the caller?s transaction, adds the key column and its index, installs write guards on PostgreSQL and
	SQLite, and fills the key of every row that has none from the
	field \a identifierField of its document. The key is made here, not by the database: SQLite LOWER() folds ASCII
	letters only. Foreign tables refresh only the local column definition.
	\param tenantBindingsTable Qualified bindings table for scoped role IDs, or empty for a global collection.
	\param isWriteGuarded	The database refuses a second active entry with the key; without it the application checks it
	\param tableSchema		Schema of the table, may be empty
	\param tableName		The table, not quoted
	\param isSqlite			The database is SQLite: an index there is named with the schema, its table without it
	\param keyColumn		The key column, not quoted
	\param identifierField	The field of the document JSON with the identifier
	\return False with \a errorMessage if the column could not be added or filled. A document that cannot be parsed
			keeps no key and is reported in \a warnings, and so is the number of keys that more than one active entry
			has (identifiers given before the check that differ only in case).
*/
bool EnsureKeyColumn(
			const imtdb::IDatabaseEngine& databaseEngine,
			const QByteArray& tableSchema,
			const QByteArray& tableName,
			bool isSqlite,
			const QString& keyColumn,
			const QString& identifierField,
			QString& errorMessage,
			QStringList& warnings,
			const QString& tenantBindingsTable = QString(),
			bool isWriteGuarded = true);

/**
	The key column in a selection: replaces the JSON field of the same name, which the documents do not have.
*/
QString GetColumnSql(const QString& keyColumn, const QString& tableAlias);


} // namespace IdentifierKeyColumn


} // namespace imtauthdb
