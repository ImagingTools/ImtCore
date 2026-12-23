// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtSql/QSqlError>

// ImtCore includes
#include <imtdb/IDatabaseEngine.h>


namespace imtdb
{


/**
	Unique indexes of a document table (CSqlDatabaseDocumentDelegateCompBase): one row per revision number of a
	document, \c <Table>DocumentRevisionUniqueIndex, and one Active row per document, \c <Table>ActiveDocumentUniqueIndex.
	With them, the second of two concurrent writers of one document is refused instead of leaving two Active revisions.
	A name longer than PostgreSQL keeps (63 bytes) is the start of the table name, \c _ and a hash of the full name.
*/
namespace DocumentTableIndexes
{


struct EnsureResult
{
	/**
		Indexes that were created.
	*/
	QStringList createdIndexes;

	/**
		Rows set to InActive because their document had more than one current (Active or Disabled) row; the highest
		revision stays current.
	*/
	int deactivatedRows = 0;

	/**
		Rows removed because another row of their document had the same revision number; the current row, otherwise
		the newest, stays.
	*/
	int removedRows = 0;

	/**
		The table has no column "State" yet: a running migration has still to convert it. Nothing was done, the
		migration has to create the indexes after the conversion, otherwise they come with the next start.
	*/
	bool isConversionPending = false;
};


QString GetRevisionIndexName(const QString& tableName);
QString GetActiveIndexName(const QString& tableName);

/**
	Creates the indexes that the table does not have yet, each in its own transaction. Before an index is created, the
	rows that would violate it are repaired (see EnsureResult); nothing is done for an index that exists, nor for a view
	or a foreign table, which is indexed where its rows are stored. Inside an open transaction a savepoint is used
	instead of an own transaction, so that a failure does not end the outer one.
	\param tableSchema	Schema of the table, may be empty
	\param tableName	The table, not quoted
	\param isSqlite		The database is SQLite, otherwise PostgreSQL
	\return False with \a errorMessage if an index could not be created; \a result holds what was done until then.
*/
bool EnsureIndexes(
			const IDatabaseEngine& databaseEngine,
			const QByteArray& tableSchema,
			const QString& tableName,
			bool isSqlite,
			EnsureResult& result,
			QString& errorMessage);

/**
	Tells whether \a error is a refusal by one of the indexes of \a tableName, i.e. a concurrent change of a document.
*/
bool IsWriteConflict(const QSqlError& error, const QString& tableName);

/**
	Returns the table written by \a sqlQuery whose document index refused the write, or an empty string.
*/
QString GetWriteConflictTable(const QSqlError& error, const QString& sqlQuery);


} // namespace DocumentTableIndexes


} // namespace imtdb


