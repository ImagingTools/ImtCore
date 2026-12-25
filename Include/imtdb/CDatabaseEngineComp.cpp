// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdb/CDatabaseEngineComp.h>


// Qt includes
#include <QtCore/QCoreApplication>
#include <QtCore/QDataStream>
#include <QtCore/QFileInfo>
#include <QtCore/QRegularExpression>
#include <QtCore/QStringList>
#include <QtCore/QThread>
#include <QtCore/QUuid>
#include <QtSql/QSqlDriver>

// ImtCore includes
#include <imtbase/CApplicationThreadCalls.h>
#include <imtdb/imtdb.h>
#include <imtdb/CScriptedDatabaseAccessSettingsComp.h>


namespace imtdb
{


// The connection can be shared by several engine components on the same thread.
constexpr char s_transactionActive[] = "imtdbTransactionActive";


// public methods

CDatabaseEngineComp::CDatabaseEngineComp()
	:m_databaseAccessObserver(*this)
{
}


// reimplemented (IDatabaseEngine)

bool CDatabaseEngineComp::BeginTransaction() const
{
	if (!EnsureDatabaseConnected()){
		return false;
	}

	QSqlDatabase database = QSqlDatabase::database(GetConnectionName());
	if (!database.transaction()){
		return false;
	}

	database.driver()->setProperty(s_transactionActive, true);

	return true;
}


bool CDatabaseEngineComp::FinishTransaction() const
{
	if (!EnsureDatabaseConnected()){
		return false;
	}

	QSqlDatabase database = QSqlDatabase::database(GetConnectionName());
	const bool isCommitted = database.commit();

	// SQLite keeps the transaction after a refused COMMIT (another connection reads), a database server has ended it
	const bool isSqlite = GetDatabaseDriverId().compare(QByteArrayLiteral("QSQLITE"), Qt::CaseInsensitive) == 0;
	if (isCommitted || !isSqlite){
		database.driver()->setProperty(s_transactionActive, false);
	}

	return isCommitted;
}


bool CDatabaseEngineComp::CancelTransaction() const
{
	if (!EnsureDatabaseConnected()){
		return false;
	}

	QSqlDatabase database = QSqlDatabase::database(GetConnectionName());
	const bool isRolledBack = database.rollback();
	database.driver()->setProperty(s_transactionActive, false);

	return isRolledBack;
}


bool CDatabaseEngineComp::IsTransactionActive() const
{
	const QSqlDatabase database = QSqlDatabase::database(GetConnectionName(), false);

	return database.isOpen() && database.driver()->property(s_transactionActive).toBool();
}

QByteArray CDatabaseEngineComp::GetDatabaseDriverId() const
{
	return *m_dbTypeAttrPtr;
}


QSqlQuery CDatabaseEngineComp::ExecSqlQuery(const QByteArray& queryString, QSqlError* sqlErrorPtr, bool isForwardOnly) const
{
	if (!EnsureDatabaseConnected(sqlErrorPtr)){
		return QSqlQuery();
	}

	QSqlDatabase databaseConnection = QSqlDatabase::database(GetConnectionName());

	QSqlQuery retVal(databaseConnection);

	retVal.setForwardOnly(isForwardOnly);

	bool success = retVal.exec(queryString);
	const QSqlError queryError = retVal.lastError();
	if (!success){
		if (sqlErrorPtr != nullptr){
			*sqlErrorPtr = queryError;
		}

		SendErrorMessage(0, QStringLiteral("Database query failed: '%1', SQL-statement: '%2'").arg(queryError.text(), RedactSqlForLog(QString::fromUtf8(queryString))), __FILE__);

		return QSqlQuery();
	}

	const QSqlError dbError = databaseConnection.lastError();
	if (sqlErrorPtr != nullptr) {
		*sqlErrorPtr = dbError.type() != QSqlError::NoError ? dbError : queryError;
	}

	if (dbError.type() != QSqlError::NoError || queryError.type() != QSqlError::NoError) {
		qCritical() << __FILE__ << __LINE__
					<< "\n\t| what() sqlError Occured"
					<< "\n\t| Database error" << dbError.text()
					<< "\n\t| Query error" << queryError.text()
					<< "\n\t| Executed query" << RedactSqlForLog(QString::fromUtf8(queryString));
	}

	return retVal;
}


QSqlQuery CDatabaseEngineComp::ExecSqlQuery(
			const QByteArray& queryString,
			const QVariantMap& bindValues,
			QSqlError* sqlError,
			bool isForwardOnly) const
{
	if (!EnsureDatabaseConnected(sqlError)){
		return QSqlQuery();
	}

	QSqlDatabase databaseConnection = QSqlDatabase::database(GetConnectionName());

	QSqlQuery retVal(databaseConnection);

	retVal.setForwardOnly(isForwardOnly);
	retVal.prepare(queryString);

	for(auto value = bindValues.cbegin(); value != bindValues.cend(); ++ value){
		retVal.bindValue(value.key(), *value);
	}

	retVal.exec();

	const QSqlError queryError = retVal.lastError();
	const QSqlError dbError = databaseConnection.lastError();
	if (sqlError != nullptr){
		*sqlError = dbError.type() != QSqlError::NoError ? dbError : queryError;
	}

	if ((dbError.type() != QSqlError::NoError) || (retVal.lastError().type() != QSqlError::NoError)){
		// Only the names of the bound values are logged: the values can be credentials (password hashes, token hashes)
		// or personal data. The executed query is not logged either, a driver without prepared statements puts the
		// values into it. Literals of the query are redacted as in the statements without bound values.
		qCritical() << __FILE__ << __LINE__
					<< "\n\t| what(): sqlError Occured"
					<< "\n\t| Database error" << dbError.text()
					<< "\n\t| Query error" << queryError.text()
					<< "\n\t| Query" << RedactSqlForLog(QString::fromUtf8(queryString))
					<< "\n\t| Bound names" << bindValues.keys();
	}

	return retVal;
}


QSqlQuery CDatabaseEngineComp::ExecSqlQueryFromFile(const QString& filePath, QSqlError* sqlError, bool isForwardOnly) const
{
	QFile sqlQuetyFile(filePath);

	sqlQuetyFile.open(QFile::ReadOnly);

	QByteArray queryString = sqlQuetyFile.readAll();

	sqlQuetyFile.close();

	return ExecSqlQuery(queryString, sqlError, isForwardOnly);
}


QSqlQuery CDatabaseEngineComp::ExecSqlQueryFromFile(
			const QString& filePath,
			const QVariantMap& bindValues,
			QSqlError* sqlError,
			bool isForwardOnly) const
{
	QFile sqlQuetyFile(filePath);

	sqlQuetyFile.open(QFile::ReadOnly);

	QByteArray queryString = sqlQuetyFile.readAll();

	sqlQuetyFile.close();

	return ExecSqlQuery(queryString, bindValues, sqlError, isForwardOnly);
}


// reimplemented (IDatabaseServerConnectionChecker)

IDatabaseServerConnectionChecker::DatabaseState CDatabaseEngineComp::CheckDatabaseConnection(QString& errorMessage) const
{
	const QByteArray driverId = GetDatabaseDriverId();
	if (driverId.compare(QByteArrayLiteral("QSQLITE"), Qt::CaseInsensitive) == 0){
		return QFileInfo::exists(GetDatabasePath()) ? DS_EXISTS : DS_MISSING;
	}

	if (driverId.compare(QByteArrayLiteral("QPSQL"), Qt::CaseInsensitive) != 0){
		errorMessage = QStringLiteral("The database cannot be checked with the driver '%1'").arg(QString::fromUtf8(driverId));

		return DS_NOT_CONNECTED;
	}

	QVariantMap bindValues;
	bindValues.insert(QStringLiteral(":DatabaseName"), GetDatabaseName());

	bool hasRow = false;
	if (!QueryMaintenanceDatabase(QStringLiteral("SELECT 1 FROM pg_database WHERE datname = :DatabaseName"), bindValues, hasRow, errorMessage)){
		return DS_NOT_CONNECTED;
	}

	return hasRow ? DS_EXISTS : DS_MISSING;
}


// private methods

bool CDatabaseEngineComp::QueryMaintenanceDatabase(const QString& query, const QVariantMap& bindValues, bool& hasRow, QString& errorMessage) const
{
	hasRow = false;

	// This is invoked off CSystemStatusComp's periodic health-check timer via QtConcurrent::run(), so
	// overlapping calls from different worker-pool threads are expected (more likely to actually overlap
	// under load, when a check takes long enough that the next timer tick fires before it finishes).
	// Using the fixed, shared *m_maintenanceDatabaseNameAttrPtr as the QSqlDatabase connection name (as
	// before) meant one thread's removeDatabase() could fire while another thread's connection of the
	// same name was still open - Qt then prints "connection 'X' is still in use, all queries will cease
	// to work" and every further query on that connection name breaks, cascading into failures across
	// the whole server. A unique name per call sidesteps this entirely; this connection is only ever
	// opened, closed and torn down within this single call, so there's no need to share or reuse it.
	const QString connectionName = QStringLiteral("%1-check-%2")
		.arg(*m_maintenanceDatabaseNameAttrPtr, QUuid::createUuid().toString(QUuid::WithoutBraces));

	bool isConnected = false;
	{
		QSqlDatabase maintainanceDb = QSqlDatabase::addDatabase(*m_dbTypeAttrPtr, connectionName);

		maintainanceDb.setConnectOptions(GetConnectionOptionsString(*m_dbTypeAttrPtr));

		maintainanceDb.setHostName(GetHostName());
		maintainanceDb.setUserName(GetUserName());
		maintainanceDb.setPassword(GetPassword());
		maintainanceDb.setDatabaseName(*m_maintenanceDatabaseNameAttrPtr);
		maintainanceDb.setPort(GetPort());

		isConnected = maintainanceDb.open();

		if (!isConnected){
			QSqlError sqlError = maintainanceDb.lastError();
			errorMessage = sqlError.text();
		}
		else{
			QSqlQuery sqlQuery(maintainanceDb);
			sqlQuery.prepare(query);
			for (QVariantMap::const_iterator it = bindValues.constBegin(); it != bindValues.constEnd(); ++it){
				sqlQuery.bindValue(it.key(), it.value());
			}

			if (sqlQuery.exec()){
				hasRow = sqlQuery.next();
			}
			else{
				errorMessage = sqlQuery.lastError().text();
				isConnected = false;
			}
		}

		maintainanceDb.close();
	}
	// maintainanceDb must be out of scope (no live QSqlDatabase handle referencing connectionName) before
	// removeDatabase, otherwise Qt warns "connection still in use" even though we just closed it ourselves.
	QSqlDatabase::removeDatabase(connectionName);

	return isConnected;
}


void CDatabaseEngineComp::DrectBindValue(QByteArray* string, const QByteArray& what, const QByteArray& expr)
{
	QRegularExpression regExp(what);

	QRegularExpressionMatchIterator globalMatch = regExp.globalMatch(*string);
	while(globalMatch.hasNext()){
		QRegularExpressionMatch regMatch = globalMatch.next();
		if (regMatch.capturedEnd() < string->length()-1){
			QChar nextSym = string->at(regMatch.capturedEnd());
			if (!nextSym.isLetter()){
				string->replace(regMatch.capturedStart(), regMatch.capturedLength(), expr);
			}
		}
		else{
			string->replace(regMatch.capturedStart(), string->length() - 1, expr);
		}
	}
}


void CDatabaseEngineComp::DrectBindValueInsertDefault(QByteArray* string, const QByteArray& what)
{
	CDatabaseEngineComp::DrectBindValue(string, what, QByteArrayLiteral(" DEFAULT "));
}


void CDatabaseEngineComp::DrectBindValueUpdateDefault(QByteArray* string, const QByteArray& what)
{
	QByteArray newValue = what;
	if (newValue.startsWith(':')){
		newValue.remove(0, 1);
		newValue.append('"');
		newValue.prepend('"');

		CDatabaseEngineComp::DrectBindValue(string, what, newValue);
	}
}


// protected methods

bool CDatabaseEngineComp::OpenDatabase() const
{
	bool retVal = false;

	QSqlDatabase databaseConnection = QSqlDatabase::database(GetConnectionName());
	if (databaseConnection.isOpen()){
		databaseConnection.close();
	}

	QByteArray databaseDriverTypeId = *m_dbTypeAttrPtr;

	databaseConnection = InitDatabase(databaseDriverTypeId);

	retVal = databaseConnection.open();
	if (retVal){
		retVal = ConfigureConnection(databaseConnection);
	}

	return retVal;
}


bool CDatabaseEngineComp::CreateDatabase(int flags) const
{
	if ((*m_maintenanceDatabaseNameAttrPtr).isEmpty()){
		SendCriticalMessage(0, QObject::tr("Maintenance database name was not set"));

		return false;
	}

	bool retVal = true;
	QString rollbackQuery;

	if (flags & DCF_CREATE_DATABASE){
		retVal = CreateDatabaseInstance();

		rollbackQuery = QStringLiteral("DROP DATABASE %1").arg(GetDatabaseName());
	}

	if (retVal){
		QByteArray databaseDriverTypeId = *m_dbTypeAttrPtr;
		QSqlDatabase databaseConnection = InitDatabase(databaseDriverTypeId);

		// Open the database
		retVal = databaseConnection.open();
		if (!retVal){
			SendErrorMessage(0, QStringLiteral("\n\t| Database could not be connected""\n\t| Error: %1").arg(databaseConnection.lastError().text()));

			return retVal;
		}

		if (!ConfigureConnection(databaseConnection)){
			return false;
		}

		if (flags & DCF_CREATE_DATABASE_META){
			retVal = CreateDatabaseMetaInfo();
			if (!retVal && !rollbackQuery.isEmpty()){
				// If the creation of the revision tables was failed, remove newly created database:
				ExecSqlQuery(rollbackQuery.toUtf8());
			}
		}

		if (flags & DCF_EXECUTE_PATCHES){
			if (retVal && (*m_autoCreateTablesAttrPtr > 0)){
				retVal = ExecuteDatabasePatches();
				if (!retVal && !rollbackQuery.isEmpty()){
					// If the execution of patches was failed, remove newly created database:
					ExecSqlQuery(rollbackQuery.toLocal8Bit());
				}
			}
		}
	}

	return retVal;
}


bool CDatabaseEngineComp::ExecuteDatabasePatches() const
{
	if (!m_migrationControllerCompPtr.IsValid()){
		return false;
	}

	int newRevision;
	int databaseVersion = GetDatabaseVersion();

	if(!BeginTransaction()){
		qCritical() << __FILE__ << __LINE__
					<< "\n\t| what(): Transaction could not be started"
					<< "\n\t| Error: " << QSqlDatabase::database(GetConnectionName()).lastError().text();

		SendErrorMessage(0, QStringLiteral("Transaction could not be started: %1").arg(QSqlDatabase::database(GetConnectionName()).lastError().text()), __FILE__);

		return false;
	}

	bool retVal = m_migrationControllerCompPtr->DoMigration(newRevision, istd::CIntRange(databaseVersion + 1, -1));
	if (!retVal){
		CancelTransaction();

		return false;
	}
	if (newRevision >= 0){
		// Set max revision to database
		QSqlError sqlError;
		QVariantMap valuesRevision({ {QStringLiteral(":Revision"), newRevision} });
		ExecSqlQueryFromFile(GetSqlResourcePath(*this, QStringLiteral("SetRevision.sql")), valuesRevision, &sqlError);

		if (sqlError.type() != QSqlError::NoError){
			SendErrorMessage(0, QStringLiteral("Execution of SetRevision.sql failed: '%1'").arg(sqlError.text()), __FILE__);

			CancelTransaction();

			return false;
		}
	}

	if(!FinishTransaction()){
		qCritical() << __FILE__ << __LINE__
					<< "\n\t| what(): Transaction could not be finished"
					<< "\n\t| Error: " << QSqlDatabase::database(GetConnectionName()).lastError().text();

		SendErrorMessage(0, QStringLiteral("Transaction could not be finished: %1").arg(QSqlDatabase::database(GetConnectionName()).lastError().text()), __FILE__);

		return false;
	}

	return retVal;
}


void CDatabaseEngineComp::OnDatabaseAccessChanged(
		const istd::IChangeable::ChangeSet& /*changeSet*/,
		const imtdb::IDatabaseLoginSettings* databaseAccessSettingsPtr)
{
	Q_ASSERT(databaseAccessSettingsPtr != nullptr);
	if (databaseAccessSettingsPtr == nullptr){
		EnsureDatabaseCreated();

		return;
	}

	/*
		The settings described by a schema are read only once QCoreApplication exists: before it they give their defaults,
		and the database would be opened by them, or even created and patched (another database, server or user).
		Usually the engine is created by the application; when it is created before (e.g. through a component created
		with the composite, also in another thread), the database is set up in the thread of the application, as soon
		as it runs. The settings of other kinds are taken at once, as before.
	*/
	if ((QCoreApplication::instance() == nullptr) && (dynamic_cast<const CScriptedDatabaseAccessSettingsComp*>(databaseAccessSettingsPtr) != nullptr)){
		if (!m_isSetUpPending.exchange(true)){
			imtbase::CApplicationThreadCalls::Post(this, [this](){
				MakePendingSetUp();
			});
		}

		return;
	}

	// The settings changed before the deferred set-up was made: it is made now, with them. A change during the set-up
	// (e.g. the settings loaded by it, in its thread) is taken by the set-up itself
	if (m_isSetUpPending){
		if (m_setUpThreadId != QThread::currentThreadId()){
			MakePendingSetUp();
		}

		return;
	}

	SetUpDatabase(*databaseAccessSettingsPtr);
}


void CDatabaseEngineComp::MakePendingSetUp()
{
	std::lock_guard lock(m_setUpMutex);
	if (!m_isSetUpPending){
		return;
	}

	m_setUpThreadId = QThread::currentThreadId();

	if (!m_shuttingDown && m_databaseAccessSettingsCompPtr.IsValid()){
		SetUpDatabase(*m_databaseAccessSettingsCompPtr);
	}

	m_setUpThreadId = nullptr;
	m_isSetUpPending = false;
}


void CDatabaseEngineComp::SetUpDatabase(const imtdb::IDatabaseLoginSettings& databaseAccessSettings)
{
	EnsureDatabaseCreated();

	m_workingAccessSettings.CopyFrom(databaseAccessSettings);
}


QSqlDatabase CDatabaseEngineComp::InitDatabase(const QByteArray& databaseDriverTypeId) const
{
	QSqlDatabase databaseConnection = QSqlDatabase::addDatabase(databaseDriverTypeId, GetConnectionName());

	databaseConnection.setConnectOptions(GetConnectionOptionsString(databaseDriverTypeId));

	QString databaseName = GetDatabaseName();
	if (databaseDriverTypeId.compare(QByteArrayLiteral("QODBC"), Qt::CaseInsensitive) == 0){
	}
	else if (databaseDriverTypeId.compare(QByteArrayLiteral("QSQLITE"), Qt::CaseInsensitive) == 0){
		databaseName = GetDatabasePath();
	}
	else{
		databaseConnection.setHostName(GetHostName());
		databaseConnection.setUserName(GetUserName());
		databaseConnection.setPassword(GetPassword());
		databaseConnection.setPort(GetPort());
	}

	databaseConnection.setDatabaseName(databaseName);

	return databaseConnection;
}


// reimplemented (icomp::CComponentBase)

void CDatabaseEngineComp::OnComponentCreated()
{
	m_shuttingDown = false;

	BaseClass::OnComponentCreated();

	if (m_databaseAccessSettingsCompPtr.IsValid()){
		m_databaseAccessObserver.RegisterObject(m_databaseAccessSettingsCompPtr.GetPtr(), &CDatabaseEngineComp::OnDatabaseAccessChanged);
	}
	else{
		EnsureDatabaseCreated();
	}
}


void CDatabaseEngineComp::OnComponentDestroyed()
{
	m_shuttingDown = true;

	imtbase::CApplicationThreadCalls::Cancel(this);

	m_databaseAccessObserver.UnregisterAllObjects();

	BaseClass::OnComponentDestroyed();
}


// private methods

bool CDatabaseEngineComp::ConfigureConnection(QSqlDatabase& databaseConnection) const
{
	if (!m_connectionConfiguratorCompPtr.IsValid()){
		return true;
	}

	QString errorMessage;
	if (m_connectionConfiguratorCompPtr->ConfigureConnection(databaseConnection, errorMessage)){
		return true;
	}

	SendErrorMessage(0, QStringLiteral("The connection to the database '%1' is not set up and is not used: %2").arg(GetDatabaseName(), errorMessage), __FILE__);

	// The connection is removed, not only closed: Qt opens a closed connection again when it is requested by the name
	// (QSqlDatabase::database()), and the engine would work with it without the setup
	const QString connectionName = databaseConnection.connectionName();
	databaseConnection.close();
	databaseConnection = QSqlDatabase();
	QSqlDatabase::removeDatabase(connectionName);

	return false;
}


bool CDatabaseEngineComp::EnsureDatabaseConnected(QSqlError* sqlError) const
{
	/*
		The deferred set-up of the database is made before its first use, e.g. by a delegate creating its table when it
		is created, before the application has made the deferred call: otherwise a new database may not exist yet. The
		settings are read once QCoreApplication exists; before it the database is used as before.
	*/
	if (m_isSetUpPending && (QCoreApplication::instance() != nullptr) && (m_setUpThreadId != QThread::currentThreadId())){
		const_cast<CDatabaseEngineComp*>(this)->MakePendingSetUp();
	}

	QString databaseConnectionName = GetConnectionName();
	QSqlDatabase databaseConnection = QSqlDatabase::database(databaseConnectionName);

	{
		std::lock_guard lock(m_connectedThreadsMutex);
		QThread* threadPtr = QThread::currentThread();
		quintptr threadId = reinterpret_cast<quintptr>(QThread::currentThreadId());

		if (m_connectedThreads.count(threadId) == 0) {
			connect(threadPtr, &QThread::finished, this, &CDatabaseEngineComp::OnThreadFinished, Qt::DirectConnection);
			m_connectedThreads.insert(threadId);
		}
	}

	bool isOpened = databaseConnection.isOpen();
	if (!isOpened){
		databaseConnection.close();

		isOpened = OpenDatabase();

		// OpenDatabase adds the connection of this name again: Qt removes the former one and leaves the handle above
		// without its driver, its error would always be "Driver not loaded". The error is the one of the new connection
		// (not opened by the request); it is invalid if the configurator has removed it, the reason is then in the log
		databaseConnection = QSqlDatabase::database(databaseConnectionName, false);
		if (!isOpened){
			const QString reason = databaseConnection.isValid() ? databaseConnection.lastError().text() : QString();

			qCritical() << __FILE__ << __LINE__
						<< "\n\t| Unable to open database"
						<< "\n\t| Error: " << reason;

			if (reason.isEmpty()){
				SendErrorMessage(0, QStringLiteral("Database '%1' could not be connected").arg(GetDatabaseName()), __FILE__);
			}
			else{
				SendErrorMessage(0, QStringLiteral("Database '%1' could not be connected: %2").arg(GetDatabaseName(), reason), __FILE__);
			}
		}
	}

	if(sqlError != nullptr){
		*sqlError = databaseConnection.isValid() ? databaseConnection.lastError() : QSqlError();

		// The caller must see that the connection is not available, the reason is in the log
		if (!isOpened && (sqlError->type() == QSqlError::NoError)){
			*sqlError = QSqlError(QString(), QStringLiteral("Database '%1' could not be connected").arg(GetDatabaseName()), QSqlError::ConnectionError);
		}
	}

	return isOpened;
}


bool CDatabaseEngineComp::EnsureDatabaseCreated() const
{
	bool retVal = OpenDatabase();
	if (!retVal){
		// A SQLite database is a file, there is no server to connect to and no database to create on it: the check of the server below is made
		// for a database server (it would open a file named as the maintenance database in the current directory)
		if (GetDatabaseDriverId().compare(QByteArrayLiteral("QSQLITE"), Qt::CaseInsensitive) == 0){
			SendErrorMessage(0, QStringLiteral("The SQLite database '%1' could not be opened").arg(GetDatabaseName()), __FILE__);

			return false;
		}

		QString errorMessage;
		const bool isServerConnected = CheckDatabaseConnection(errorMessage) != DS_NOT_CONNECTED;
		if (isServerConnected){
			if (*m_autoCreateDatabaseAttrPtr >= 1){
				return CreateDatabase(DCF_ALL);
			}
		}
		else{
			SendErrorMessage(0, QStringLiteral("Database server could not be connected: %1").arg(errorMessage), __FILE__);

			return false;
		}
	}
	else {
		if (*m_autoCreateDatabaseAttrPtr == 2){
			retVal = retVal && CreateDatabase(DCF_ALL);
		}

		retVal = retVal && EnsureDatabaseConsistency();

		retVal = retVal && ExecuteDatabasePatches();
	}

	return retVal;
}


bool CDatabaseEngineComp::EnsureDatabaseConsistency() const
{
	int databaseVersion = GetDatabaseVersion();
	// Database tables were not created
	if (databaseVersion < 0){
		return CreateDatabase(DCF_CREATE_DATABASE_META | DCF_EXECUTE_PATCHES);
	}

	return true;
}


bool CDatabaseEngineComp::CreateDatabaseInstance() const
{
	if ((*m_maintenanceDatabaseNameAttrPtr).isEmpty()){
		SendCriticalMessage(0, QObject::tr("Maintenance database name was not set"));

		return false;
	}

	bool retVal = false;
	QSqlDatabase maintainanceDb = QSqlDatabase::addDatabase(*m_dbTypeAttrPtr, *m_maintenanceDatabaseNameAttrPtr);

	maintainanceDb.setConnectOptions(GetConnectionOptionsString(*m_dbTypeAttrPtr));

	maintainanceDb.setHostName(GetHostName());
	maintainanceDb.setUserName(GetUserName());
	maintainanceDb.setPassword(GetPassword());
	maintainanceDb.setDatabaseName(*m_maintenanceDatabaseNameAttrPtr);
	maintainanceDb.setPort(GetPort());

	retVal = maintainanceDb.open();
	if (!retVal){
		SendErrorMessage(0, QStringLiteral("Maintanance database could not be opened. Error message: '%1'").arg(maintainanceDb.lastError().text()));

		return false;
	}

	QFile scriptFile(GetSqlResourcePath(*this, QStringLiteral("CreateDatabase.sql")));
	if (!scriptFile.open(QFile::ReadOnly)){
		SendErrorMessage(0, QStringLiteral("Database creation script '%1'could not be loaded").arg(scriptFile.fileName()));

		return false;
	}

	QString createDatabaseQuery = scriptFile.readAll();
	createDatabaseQuery.replace(QStringLiteral(":DatabaseName"), GetDatabaseName());

	QSqlQuery createDbQuery(maintainanceDb);
	createDbQuery.exec(createDatabaseQuery);

	QSqlError sqlError = createDbQuery.lastError();
	retVal = bool(sqlError.type() == QSqlError::ErrorType::NoError);
	if (!retVal){
		qCritical() << __FILE__ << __LINE__
					<< "\n\t| Database could not be created"
					<< "\n\t| Error: " << sqlError
					<< "\n\t| Query: " << createDatabaseQuery;

		SendErrorMessage(0,  QStringLiteral("\n\t| Database could not be created"
											"\n\t| Error: %1"
											"\n\t| Query: %2")
								.arg(sqlError.text())
								.arg(createDatabaseQuery));

	}

	maintainanceDb.close();

	// Close connection to the service database:
	QSqlDatabase::removeDatabase(*m_maintenanceDatabaseNameAttrPtr);

	return retVal;
}


bool CDatabaseEngineComp::CreateDatabaseMetaInfo() const
{
	QSqlError sqlError;

	// Create revision table in the database:
	ExecSqlQueryFromFile(GetSqlResourcePath(*this, QStringLiteral("CreateRevision.sql")), &sqlError);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, QStringLiteral("\n\t| Revision table could not be created""\n\t| Error: %1").arg(sqlError.text()));

		return false;
	}

	return true;
}


QString CDatabaseEngineComp::GetConnectionName() const
{
	quintptr threadId = reinterpret_cast<quintptr>(QThread::currentThreadId());

	return GetDatabaseName() + QStringLiteral(" - %1").arg(threadId);
}


QString CDatabaseEngineComp::GetDatabaseName() const
{
	if (m_databaseAccessSettingsCompPtr.IsValid()){
		return m_databaseAccessSettingsCompPtr->GetDatabaseName();
	}

	QString databaseName = *m_dbNameAttrPtr;

	if (databaseName.isEmpty()){
		QFileInfo fileInfo(GetDatabasePath());
		databaseName = fileInfo.fileName();
	}

	return databaseName;
}


QString CDatabaseEngineComp::GetDatabasePath() const
{
	if (m_databaseAccessSettingsCompPtr.IsValid()){
		return m_databaseAccessSettingsCompPtr->GetDatabasePath();
	}
	else{
		SendInfoMessageOnce(0, QObject::tr("Database settings were not set. Use default database configuration"));

	}

	if (!m_dbFilePathCompPtr.IsValid()){
		SendErrorMessage(0, QObject::tr("Database file path incorrect"));

		return QString();
	}
	else{
		QString databaseFilePath = m_dbFilePathCompPtr->GetPath();

		SendInfoMessageOnce(0, QObject::tr("Use database file: %1").arg(databaseFilePath));

		return databaseFilePath;
	}
}


bool CDatabaseEngineComp::IsSslConnectionRequired() const
{
	if (!m_databaseAccessSettingsCompPtr.IsValid()){
		return false;
	}

	return m_databaseAccessSettingsCompPtr->GetConnectionFlags() & IDatabaseLoginSettings::COF_SSL;
}


QString CDatabaseEngineComp::GetHostName() const
{
	if (m_databaseAccessSettingsCompPtr.IsValid()){
		return m_databaseAccessSettingsCompPtr->GetHost();
	}

	return *m_hostNameAttrPtr;
}


int CDatabaseEngineComp::GetPort() const
{
	if (m_databaseAccessSettingsCompPtr.IsValid()){
		return m_databaseAccessSettingsCompPtr->GetPort();
	}

	return *m_portAttrPtr;
}


QString CDatabaseEngineComp::GetUserName() const
{
	if (m_databaseAccessSettingsCompPtr.IsValid()){
		return m_databaseAccessSettingsCompPtr->GetUserName();
	}

	return *m_userNameAttrPtr;
}


QString CDatabaseEngineComp::GetPassword() const
{
	if (m_databaseAccessSettingsCompPtr.IsValid()){
		return m_databaseAccessSettingsCompPtr->GetPassword();
	}

	return *m_passwordAttrPtr;
}


int CDatabaseEngineComp::GetDatabaseVersion() const
{
	// A missing "Revisions" table is the expected state before the schema has been created
	// (first run against a fresh/reset database) - EnsureDatabaseConsistency() already treats
	// a negative version as "create it" and self-heals right after this call. Check existence
	// first instead of letting the SELECT fail: ExecSqlQuery() unconditionally logs every
	// failed statement as an error, so the normal first-run path was showing a scary
	// "Database query failed: no such table: Revisions" even though nothing was actually wrong.
	if (!EnsureDatabaseConnected()){
		return -1;
	}
	if (!QSqlDatabase::database(GetConnectionName()).tables().contains(QStringLiteral("Revisions"), Qt::CaseInsensitive)){
		return -1;
	}

	QSqlError sqlError;
	QSqlQuery queryGetRevision = ExecSqlQueryFromFile(GetSqlResourcePath(*this, QStringLiteral("GetRevision.sql")), &sqlError);
	if (sqlError.type() != QSqlError::NoError){
		return -1;
	}

	if (queryGetRevision.next()){
		return queryGetRevision.value(0).toInt();
	}

	return -1;
}


QString CDatabaseEngineComp::GetConnectionOptionsString(const QByteArray& databaseDriverId) const
{
	QStringList options;

	// libpq applies the last occurrence of a parameter, so the explicit options must follow the flag-based ones.
	if ((databaseDriverId == QByteArrayLiteral("QPSQL")) && IsSslConnectionRequired()){
		options << QStringLiteral("sslmode=require");
	}

	if (m_connectOptionsAttrPtr.IsValid() && !(*m_connectOptionsAttrPtr).isEmpty()){
		options << *m_connectOptionsAttrPtr;
	}

	return options.join(QLatin1Char(';'));
}


bool CDatabaseEngineComp::ExecuteTransaction(const QByteArray& sqlQuery) const
{
	if(!BeginTransaction()){
		qCritical() << __FILE__ << __LINE__
					<< "\n\t| what(): Transaction could not be started"
					<< "\n\t| Error: " << QSqlDatabase::database(GetConnectionName()).lastError().text();

		SendErrorMessage(0, QStringLiteral("Transaction could not be started: %1").arg(QSqlDatabase::database(GetConnectionName()).lastError().text()), __FILE__);

		return false;
	}

	QByteArray singleQuery;

	for (const char* ch = sqlQuery.begin(); ch != sqlQuery.end(); ch++){
		if (*ch != ';'){
			singleQuery.append(*ch);

			continue;
		}

		if (!singleQuery.isEmpty()){
			QSqlError error;
			ExecSqlQuery(singleQuery, &error);
			if (error.type() != QSqlError::NoError){
				SendErrorMessage(0, error.text(), __FILE__);

				CancelTransaction();

				return false;
			}

			singleQuery.clear();
		}
	}

	if (!singleQuery.isEmpty()){
		QSqlError error;
		ExecSqlQuery(singleQuery, &error);
		if (error.type() != QSqlError::NoError){
			SendErrorMessage(0, error.text(), __FILE__);

			CancelTransaction();

			return false;
		}
	}

	if(!FinishTransaction()){
		qCritical() << __FILE__ << __LINE__
					<< "\n\t| what(): Transaction could not be finished"
					<< "\n\t| Error: " << QSqlDatabase::database(GetConnectionName()).lastError().text();

		SendErrorMessage(0, QStringLiteral("Transaction could not be finished: %1").arg(QSqlDatabase::database(GetConnectionName()).lastError().text()), __FILE__);

		return false;
	}
	return true;
}


// private slots

void CDatabaseEngineComp::OnThreadFinished()
{
	// Called on the finishing thread itself (the connection is a direct one), so
	// GetConnectionName() and currentThreadId() still describe that thread.
	QThread* threadPtr = QThread::currentThread();

	{
		std::lock_guard lock(m_connectedThreadsMutex);

		// The key is an operating system thread id, and the system reuses it once the thread
		// is gone. Leaving it behind made EnsureDatabaseConnected() take its "already known"
		// branch for the next thread that inherits the id, so that thread never connected to
		// its own finished() and its connection was never removed.
		m_connectedThreads.erase(reinterpret_cast<quintptr>(QThread::currentThreadId()));
	}

	// A QThread object may be started again after it has finished; without this the restarted
	// thread would be connected a second time and remove its connection twice.
	disconnect(threadPtr, &QThread::finished, this, &CDatabaseEngineComp::OnThreadFinished);

	if (m_shuttingDown){
		return;
	}

	QString connectionName = GetConnectionName();

	QSqlDatabase::removeDatabase(connectionName);
}


} // namespace imtdb
