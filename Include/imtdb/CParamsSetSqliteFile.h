// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QString>
#include <QtCore/QVariantMap>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlQuery>

// ImtCore includes
#include <imtdb/CStoredParamsSet.h>


namespace imtdb
{


/**
	SQLite file with a parameter set (tables \c Parameters and \c ParameterLinks).
	It has its own connection to the file, so it must be used in the thread that created it.
*/
class CParamsSetSqliteFile
{
public:
	explicit CParamsSetSqliteFile(const QString& filePath);
	~CParamsSetSqliteFile();

	/**
		Read the file. It must exist.
	*/
	bool Read(CStoredParamsSet& paramsSet, QString& errorMessage) const;

	/**
		Replace the parameter set in the file. If this fails, an existing file stays as it was.
	*/
	bool Write(const CStoredParamsSet& paramsSet, QString& errorMessage) const;

private:
	Q_DISABLE_COPY(CParamsSetSqliteFile)

	bool Open(QSqlDatabase& database, QString& errorMessage) const;

	static bool ReadTablesVersion(QSqlQuery& query, QString& errorMessage);
	static bool ReadValues(QSqlQuery& query, CStoredParamsSet& paramsSet, QString& errorMessage);
	static bool ReadLinks(QSqlQuery& query, CStoredParamsSet& paramsSet, QString& errorMessage);

	static bool CreateTables(QSqlQuery& query, QString& errorMessage);
	static bool WriteValues(QSqlQuery& query, const CStoredParamsSet::Values& values, QString& errorMessage);
	static bool WriteLinks(QSqlQuery& query, const CStoredParamsSet::Links& links, QString& errorMessage);

	static bool Execute(
				QSqlQuery& query,
				const QString& statement,
				QString& errorMessage,
				const QVariantMap& bindValues = QVariantMap());

private:
	QString m_connectionName;
};


} // namespace imtdb


