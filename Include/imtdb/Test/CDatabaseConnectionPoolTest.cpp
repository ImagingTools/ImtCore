// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CDatabaseConnectionPoolTest.h"


// STL includes
#include <atomic>
#include <functional>
#include <memory>
#include <vector>

// Qt includes
#include <QtCore/QElapsedTimer>
#include <QtCore/QMutex>
#include <QtCore/QSemaphore>
#include <QtCore/QSet>
#include <QtCore/QThread>
#include <QtCore/QTemporaryDir>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlDriver>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>

// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <istd/CChangeNotifier.h>

// ImtCore includes
#include <imtbase/CThreadWorkScope.h>
#include <imtdb/CDatabaseAccessSettingsComp.h>
#include <imtdb/CDatabaseConnectionPool.h>
#include <imtdb/CDatabaseEngineComp.h>
#include <imthttp/Test/TSimModelComponentPtr.h>

// Test includes
#include "CEngines.h"


#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
	#define IMT_NEEDS_SHARED_CONNECTIONS()
#else
	#define IMT_NEEDS_SHARED_CONNECTIONS() QSKIP("A connection can be given to another thread since Qt 6.8")
#endif


namespace
{


typedef imtdb::CDatabaseConnectionPool Pool;


Pool::Limits MakeLimits(int maxConnections, int waitTimeoutMs = 10000, int idleTimeoutMs = 60000)
{
	Pool::Limits retVal;
	retVal.maxConnections = maxConnections;
	retVal.waitTimeoutMs = waitTimeoutMs;
	retVal.idleTimeoutMs = idleTimeoutMs;

	return retVal;
}


class CThreads
{
public:
	~CThreads() { Wait(); }

	void Start(std::function<void()> function)
	{
		m_threads.emplace_back(QThread::create(std::move(function)));
		m_threads.back()->start();
	}

	bool Wait()
	{
		bool retVal = true;
		for (const std::unique_ptr<QThread>& threadPtr : m_threads){
			retVal = threadPtr->wait(60000) && retVal;
		}

		return retVal;
	}

private:
	std::vector<std::unique_ptr<QThread>> m_threads;
};


/**
	Open the connection of the current thread as the engine does it.
*/
bool OpenConnection(const Pool& pool, const QString& databasePath)
{
	const QString connectionName = pool.GetConnectionName();
	if (QSqlDatabase::contains(connectionName)){
		return QSqlDatabase::database(connectionName, false).isOpen();
	}

	QSqlDatabase database = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName);
	database.setDatabaseName(databasePath);

	return database.open();
}


bool Exec(imtdb::IDatabaseEngine& engine, const QByteArray& query)
{
	QSqlError error;
	engine.ExecSqlQuery(query, &error);

	return error.type() == QSqlError::NoError;
}


int GetValue(imtdb::IDatabaseEngine& engine, const QByteArray& queryString)
{
	QSqlQuery query = engine.ExecSqlQuery(queryString);

	return query.next() ? query.value(0).toInt() : -1;
}


imtdb::CDatabaseEngineComp* GetEngineComp(CEngines& engines)
{
	return dynamic_cast<imtdb::CDatabaseEngineComp*>(engines.GetConfiguredEngine());
}


/**
	An engine whose settings can be changed: it works with one of two databases, both have the table \c a.
*/
class CSwitchedEngine
{
public:
	CSwitchedEngine()
	{
		for (const QString& name : {QStringLiteral("first"), QStringLiteral("second")}){
			ExecInFile(name, QStringLiteral("CREATE TABLE a(id INTEGER)"));
		}

		m_settings->SetIdAttr("DbName", "switched");
		m_settings->InitComponent();
		m_settings->SetDatabaseName(QStringLiteral("switched"));
		m_settings->SetDatabasePath(GetPath(QStringLiteral("first")));

		m_engine.SetIdAttr("DbType", "QSQLITE");
		m_engine.SetRef("DatabaseAccessSettings", m_settings);
		m_engine.InitComponent();
	}

	~CSwitchedEngine()
	{
		// As a container of the components does it, see TSimModelComponentPtr
		m_engine.SetComponentContext(icomp::IComponentContextSharedPtr(), nullptr, false);
	}

	imtdb::CDatabaseEngineComp& GetEngine() { return m_engine; }

	void Switch(const QString& name)
	{
		istd::CChangeNotifier notifier(&*m_settings);

		m_settings->SetDatabasePath(GetPath(name));
	}

	/**
		Read the file with a connection of its own, only what is committed is seen.
	*/
	int GetSum(const QString& name) const { return ExecInFile(name, QStringLiteral("SELECT COALESCE(SUM(id), 0) FROM a")); }

private:
	QString GetPath(const QString& name) const { return m_dir.filePath(name + QStringLiteral(".sqlite")); }

	int ExecInFile(const QString& name, const QString& queryString) const
	{
		int retVal = -1;
		{
			QSqlDatabase database = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("check"));
			database.setDatabaseName(GetPath(name));
			database.open();
			QSqlQuery query(database);
			if (query.exec(queryString) && query.next()){
				retVal = query.value(0).toInt();
			}
		}
		QSqlDatabase::removeDatabase(QStringLiteral("check"));

		return retVal;
	}

	QTemporaryDir m_dir;
	TSimModelComponentPtr<imtdb::CDatabaseAccessSettingsComp> m_settings;
	icomp::TSimComponentWrap<imtdb::CDatabaseEngineComp> m_engine;
};


} // namespace


void CDatabaseConnectionPoolTest::ThreadKeepsItsConnectionDuringTheWork()
{
	Pool pool(QStringLiteral("test"), MakeLimits(2));
	QVERIFY(pool.GetConnectionName().isEmpty());

	bool isNew = false;
	QVERIFY(pool.Acquire(isNew));
	QVERIFY(isNew);

	const QString connectionName = pool.GetConnectionName();
	QVERIFY(!connectionName.isEmpty());

	QVERIFY(pool.Acquire(isNew));
	QVERIFY(!isNew);
	QCOMPARE(pool.GetConnectionName(), connectionName);
	QCOMPARE(pool.GetState().connectionCount, 1);

	QVERIFY(pool.Release());
	QVERIFY(pool.GetConnectionName().isEmpty());

	// It has never been opened, so there is nothing to keep
	QCOMPARE(pool.GetState().connectionCount, 0);
}


void CDatabaseConnectionPoolTest::ConnectionIsReusedByAnotherThread()
{
	IMT_NEEDS_SHARED_CONNECTIONS();

	QTemporaryDir dir;
	const QString path = dir.filePath("test.db");
	Pool pool(QStringLiteral("test"), MakeLimits(5));

	QStringList names;
	for (int index = 0; index < 3; ++index){
		CThreads threads;
		threads.Start([&](){
			bool isNew = false;
			if (pool.Acquire(isNew) && OpenConnection(pool, path)){
				names << pool.GetConnectionName();
				QSqlQuery(QSqlDatabase::database(pool.GetConnectionName())).exec("CREATE TABLE IF NOT EXISTS a(id INTEGER)");
			}
			pool.Release();
		});
		QVERIFY(threads.Wait());
	}

	QCOMPARE(names.size(), 3);
	QCOMPARE(QSet<QString>(names.cbegin(), names.cend()).size(), 1);
	QCOMPARE(pool.GetState().connectionCount, 1);
	QCOMPARE(pool.GetState().freeCount, 1);
}


void CDatabaseConnectionPoolTest::NumberOfConnectionsIsLimited()
{
	QTemporaryDir dir;
	const QString path = dir.filePath("test.db");
	Pool pool(QStringLiteral("test"), MakeLimits(3));

	std::atomic<int> runningCount{0};
	std::atomic<int> maxRunningCount{0};
	std::atomic<int> successCount{0};
	{
		CThreads threads;
		for (int index = 0; index < 40; ++index){
			threads.Start([&](){
				bool isNew = false;
				if (!pool.Acquire(isNew)){
					return;
				}

				const int count = ++runningCount;
				int maxCount = maxRunningCount;
				while ((count > maxCount) && !maxRunningCount.compare_exchange_weak(maxCount, count)){
				}

				if (OpenConnection(pool, path)){
					++successCount;
				}
				QThread::msleep(5);
				--runningCount;

				pool.Release();
			});
		}
		QVERIFY(threads.Wait());
	}

	QCOMPARE(successCount.load(), 40);
	QCOMPARE(maxRunningCount.load(), 3);
	QVERIFY(pool.GetState().connectionCount <= 3);
	QCOMPARE(pool.GetState().waitingThreadCount, 0);
}


void CDatabaseConnectionPoolTest::ThreadGetsAConnectionThatBecomesFree()
{
	Pool pool(QStringLiteral("test"), MakeLimits(1));

	QSemaphore isTaken;
	QSemaphore canRelease;
	bool isSecondServed = false;

	CThreads threads;
	threads.Start([&](){
		bool isNew = false;
		pool.Acquire(isNew);
		isTaken.release();
		canRelease.tryAcquire(1, 10000);
		pool.Release();
	});
	QVERIFY(isTaken.tryAcquire(1, 10000));

	threads.Start([&](){
		bool isNew = false;
		isSecondServed = pool.Acquire(isNew);
		pool.Release();
	});
	QTRY_COMPARE_WITH_TIMEOUT(pool.GetState().waitingThreadCount, 1, 5000);

	canRelease.release();
	QVERIFY(threads.Wait());
	QVERIFY(isSecondServed);
}


void CDatabaseConnectionPoolTest::WaitingEndsAtTheTimeout()
{
	Pool pool(QStringLiteral("test"), MakeLimits(1, 200));

	QSemaphore isTaken;
	QSemaphore canRelease;
	bool isServed = true;
	qint64 waitMs = 0;

	CThreads threads;
	threads.Start([&](){
		bool isNew = false;
		pool.Acquire(isNew);
		isTaken.release();
		canRelease.tryAcquire(1, 10000);
		pool.Release();
	});
	QVERIFY(isTaken.tryAcquire(1, 10000));

	CThreads waitingThreads;
	waitingThreads.Start([&](){
		QElapsedTimer timer;
		timer.start();
		bool isNew = false;
		isServed = pool.Acquire(isNew);
		waitMs = timer.elapsed();
	});
	QVERIFY(waitingThreads.Wait());
	canRelease.release();
	QVERIFY(threads.Wait());

	QVERIFY(!isServed);
	QVERIFY2((waitMs >= 190) && (waitMs < 5000), qPrintable(QString::number(waitMs)));
}


// The main thread serves the sockets of all clients
void CDatabaseConnectionPoolTest::MainThreadDoesNotWait()
{
	Pool pool(QStringLiteral("test"), MakeLimits(1));

	QSemaphore isTaken;
	QSemaphore canRelease;

	CThreads threads;
	threads.Start([&](){
		bool isNew = false;
		pool.Acquire(isNew);
		isTaken.release();
		canRelease.tryAcquire(1, 10000);
		pool.Release();
	});
	QVERIFY(isTaken.tryAcquire(1, 10000));

	QElapsedTimer timer;
	timer.start();
	bool isNew = false;
	const bool isServed = pool.Acquire(isNew);
	const qint64 waitMs = timer.elapsed();
	const int connectionCount = pool.GetState().connectionCount;
	pool.Release();
	canRelease.release();

	QVERIFY(isServed);
	QVERIFY(waitMs < 1000);
	QCOMPARE(connectionCount, 2);
	QVERIFY(threads.Wait());
}


void CDatabaseConnectionPoolTest::IdleConnectionsAreClosed()
{
	IMT_NEEDS_SHARED_CONNECTIONS();

	QTemporaryDir dir;
	Pool pool(QStringLiteral("test"), MakeLimits(5, 10000, 100));

	bool isNew = false;
	QVERIFY(pool.Acquire(isNew));
	QVERIFY(OpenConnection(pool, dir.filePath("test.db")));
	const QString connectionName = pool.GetConnectionName();
	QVERIFY(pool.Release());
	QCOMPARE(pool.GetState().freeCount, 1);
	QVERIFY(QSqlDatabase::contains(connectionName));

	QTest::qWait(150);
	pool.CloseExpired();

	QCOMPARE(pool.GetState().connectionCount, 0);
	QVERIFY(!QSqlDatabase::contains(connectionName));
}


void CDatabaseConnectionPoolTest::ForgottenTransactionIsRolledBack()
{
	IMT_NEEDS_SHARED_CONNECTIONS();

	QTemporaryDir dir;
	const QString path = dir.filePath("test.db");
	Pool pool(QStringLiteral("test"), MakeLimits(1));

	bool isNew = false;
	QVERIFY(pool.Acquire(isNew));
	QVERIFY(OpenConnection(pool, path));
	{
		QSqlDatabase database = QSqlDatabase::database(pool.GetConnectionName());
		QVERIFY(QSqlQuery(database).exec("CREATE TABLE a(id INTEGER)"));
		QVERIFY(database.transaction());
		database.driver()->setProperty(Pool::s_transactionProperty, true);
		QVERIFY(QSqlQuery(database).exec("INSERT INTO a VALUES(1)"));
	}
	QVERIFY(!pool.Release());

	QVERIFY(pool.Acquire(isNew));
	QVERIFY(OpenConnection(pool, path));
	{
		QSqlQuery query(QSqlDatabase::database(pool.GetConnectionName()));
		QVERIFY(query.exec("SELECT COUNT(*) FROM a") && query.next());
		QCOMPARE(query.value(0).toInt(), 0);
	}
	QVERIFY(pool.Release());
}


// The state of such a connection is not known, the next thread must not get it
void CDatabaseConnectionPoolTest::ConnectionWithFailedRollbackIsNotReused()
{
	IMT_NEEDS_SHARED_CONNECTIONS();

	QTemporaryDir dir;
	Pool pool(QStringLiteral("test"), MakeLimits(1));

	bool isNew = false;
	QVERIFY(pool.Acquire(isNew));
	QVERIFY(OpenConnection(pool, dir.filePath("test.db")));
	const QString connectionName = pool.GetConnectionName();
	{
		// SQLite refuses to roll back when there is no transaction
		QSqlDatabase database = QSqlDatabase::database(connectionName);
		database.driver()->setProperty(Pool::s_transactionProperty, true);
	}
	QVERIFY(!pool.Release());

	QCOMPARE(pool.GetState().connectionCount, 0);
	QCOMPARE(pool.GetState().freeCount, 0);
	QVERIFY(!QSqlDatabase::contains(connectionName));
}


void CDatabaseConnectionPoolTest::WorksOfManyThreadsShareTheConnections()
{
	IMT_NEEDS_SHARED_CONNECTIONS();

	CEngines engines;
	imtdb::CDatabaseEngineComp* enginePtr = GetEngineComp(engines);
	QVERIFY(enginePtr != nullptr);

	// The threads live as the threads of the server do: all of them work and then wait for the next work
	std::atomic<int> failureCount{0};
	QSemaphore isWorkDone;
	QSemaphore canEnd;
	CThreads threads;
	for (int index = 0; index < 100; ++index){
		threads.Start([&](){
			for (int work = 0; work < 3; ++work){
				imtbase::CThreadWorkScope workScope;
				if (GetValue(*enginePtr, "SELECT 1") != 1){
					++failureCount;
				}
			}
			isWorkDone.release();
			canEnd.tryAcquire(1, 30000);
		});
	}

	const bool isDone = isWorkDone.tryAcquire(100, 30000);
	const Pool::State state = enginePtr->GetConnectionState();
	canEnd.release(100);
	QVERIFY(threads.Wait());

	QVERIFY(isDone);
	QCOMPARE(failureCount.load(), 0);

	// The limit is the default one of the attribute; the main thread has a connection of its own
	QVERIFY2(state.connectionCount <= 26, qPrintable(QString::number(state.connectionCount)));
}


void CDatabaseConnectionPoolTest::ThreadWithoutAWorkKeepsTheConnectionUntilItEnds()
{
	CEngines engines;
	imtdb::CDatabaseEngineComp* enginePtr = GetEngineComp(engines);
	QVERIFY(enginePtr != nullptr);

	QString firstName;
	QString secondName;
	CThreads threads;
	threads.Start([&](){
		GetValue(*enginePtr, "SELECT 1");
		firstName = enginePtr->GetConnectionName();
		GetValue(*enginePtr, "SELECT 1");
		secondName = enginePtr->GetConnectionName();
	});
	QVERIFY(threads.Wait());

	QVERIFY(!firstName.isEmpty());
	QCOMPARE(secondName, firstName);

	const Pool::State state = enginePtr->GetConnectionState();
	QVERIFY(state.connectionCount - state.freeCount <= 1);
}


void CDatabaseConnectionPoolTest::TransactionOfAWorkUsesOneConnection()
{
	CEngines engines;
	imtdb::CDatabaseEngineComp* enginePtr = GetEngineComp(engines);
	QVERIFY(enginePtr != nullptr);
	QVERIFY(Exec(*enginePtr, "CREATE TABLE a(id INTEGER)"));

	QStringList names;
	int countAfterCancel = -1;
	CThreads threads;
	threads.Start([&](){
		{
			imtbase::CThreadWorkScope workScope;
			enginePtr->BeginTransaction();
			names << enginePtr->GetConnectionName();
			Exec(*enginePtr, "INSERT INTO a VALUES(1)");
			names << enginePtr->GetConnectionName();
			enginePtr->CancelTransaction();
		}

		imtbase::CThreadWorkScope workScope;
		countAfterCancel = GetValue(*enginePtr, "SELECT COUNT(*) FROM a");
	});
	QVERIFY(threads.Wait());

	QCOMPARE(names.size(), 2);
	QVERIFY(!names.first().isEmpty());
	QCOMPARE(names.last(), names.first());
	QCOMPARE(countAfterCancel, 0);
}


void CDatabaseConnectionPoolTest::WorkThatForgetsItsTransactionDoesNotHarmTheNextOne()
{
	CEngines engines;
	imtdb::CDatabaseEngineComp* enginePtr = GetEngineComp(engines);
	QVERIFY(enginePtr != nullptr);
	QVERIFY(Exec(*enginePtr, "CREATE TABLE a(id INTEGER)"));

	bool isTransactionActive = true;
	bool isNextSaved = false;
	CThreads threads;
	threads.Start([&](){
		{
			imtbase::CThreadWorkScope workScope;
			enginePtr->BeginTransaction();
			Exec(*enginePtr, "INSERT INTO a VALUES(1)");
		}

		imtbase::CThreadWorkScope workScope;
		isTransactionActive = enginePtr->IsTransactionActive();
		isNextSaved = enginePtr->BeginTransaction() && Exec(*enginePtr, "INSERT INTO a VALUES(2)") && enginePtr->FinishTransaction();
	});
	QVERIFY(threads.Wait());

	QVERIFY(!isTransactionActive);
	QVERIFY(isNextSaved);
	QCOMPARE(GetValue(*enginePtr, "SELECT SUM(id) FROM a"), 2);
}


// An explicit rollback that fails: the transaction can still be open, so the connection is closed at once
void CDatabaseConnectionPoolTest::ConnectionWithFailedCancelIsNotReused()
{
	CEngines engines;
	imtdb::CDatabaseEngineComp* enginePtr = GetEngineComp(engines);
	QVERIFY(enginePtr != nullptr);
	QVERIFY(Exec(*enginePtr, "CREATE TABLE a(id INTEGER)"));

	bool isBegun = false;
	bool isCancelled = true;
	bool isRemoved = false;
	bool isTransactionActive = true;
	bool isNextSaved = false;
	QString brokenName;
	QString nextName;
	CThreads threads;
	threads.Start([&](){
		imtbase::CThreadWorkScope workScope;
		isBegun = enginePtr->BeginTransaction();
		brokenName = enginePtr->GetConnectionName();

		// The transaction is ended behind the engine: SQLite refuses the rollback
		Exec(*enginePtr, "ROLLBACK");
		isCancelled = enginePtr->CancelTransaction();
		isRemoved = !QSqlDatabase::contains(brokenName);

		// The same work goes on with another connection
		isTransactionActive = enginePtr->IsTransactionActive();
		isNextSaved = enginePtr->BeginTransaction() && Exec(*enginePtr, "INSERT INTO a VALUES(2)") && enginePtr->FinishTransaction();
		nextName = enginePtr->GetConnectionName();
	});
	QVERIFY(threads.Wait());

	QVERIFY(isBegun);
	QVERIFY(!isCancelled);
	QVERIFY(isRemoved);
	QVERIFY(!isTransactionActive);
	QVERIFY(isNextSaved);
	QVERIFY(nextName != brokenName);
	QCOMPARE(GetValue(*enginePtr, "SELECT SUM(id) FROM a"), 2);
}


void CDatabaseConnectionPoolTest::CancelWithoutATransactionKeepsTheConnection()
{
	CEngines engines;
	imtdb::CDatabaseEngineComp* enginePtr = GetEngineComp(engines);
	QVERIFY(enginePtr != nullptr);

	imtbase::CThreadWorkScope workScope;
	QCOMPARE(GetValue(*enginePtr, "SELECT 1"), 1);
	const QString connectionName = enginePtr->GetConnectionName();

	QVERIFY(!enginePtr->CancelTransaction());

	QCOMPARE(enginePtr->GetConnectionName(), connectionName);
	QVERIFY(QSqlDatabase::contains(connectionName));
}


// The settings are changed by another thread in the middle of a transaction: nothing of it goes to the new database
void CDatabaseConnectionPoolTest::TransactionStaysInItsDatabaseWhenSettingsChange()
{
	CSwitchedEngine switched;
	imtdb::CDatabaseEngineComp& engine = switched.GetEngine();

	QSemaphore isBegun;
	QSemaphore canContinue;
	bool isCommitted = false;
	bool isNextSaved = false;
	QStringList names;

	CThreads threads;
	threads.Start([&](){
		{
			imtbase::CThreadWorkScope workScope;
			bool isSuccessful = engine.BeginTransaction() && Exec(engine, "INSERT INTO a VALUES(1)");
			names << engine.GetConnectionName();
			isBegun.release();
			canContinue.tryAcquire(1, 10000);

			isSuccessful = Exec(engine, "INSERT INTO a VALUES(2)") && isSuccessful;
			names << engine.GetConnectionName();
			isCommitted = isSuccessful && engine.IsTransactionActive() && engine.FinishTransaction();

			// The work has begun with the previous database, it ends with it
			isCommitted = Exec(engine, "INSERT INTO a VALUES(4)") && isCommitted;
		}

		imtbase::CThreadWorkScope workScope;
		isNextSaved = Exec(engine, "INSERT INTO a VALUES(100)");
	});

	QVERIFY(isBegun.tryAcquire(1, 10000));
	switched.Switch(QStringLiteral("second"));
	canContinue.release();
	QVERIFY(threads.Wait());

	QVERIFY(isCommitted);
	QCOMPARE(names.last(), names.first());
	QCOMPARE(switched.GetSum(QStringLiteral("first")), 7);
	QVERIFY(isNextSaved);
	QCOMPARE(switched.GetSum(QStringLiteral("second")), 100);
}


// The thread that changes the settings has a transaction itself: the check of the new database does not end it
void CDatabaseConnectionPoolTest::OwnTransactionStaysInItsDatabaseWhenSettingsChange()
{
	CSwitchedEngine switched;
	imtdb::CDatabaseEngineComp& engine = switched.GetEngine();

	{
		imtbase::CThreadWorkScope workScope;
		QVERIFY(engine.BeginTransaction());
		QVERIFY(Exec(engine, "INSERT INTO a VALUES(1)"));

		switched.Switch(QStringLiteral("second"));

		QVERIFY(engine.IsTransactionActive());
		QVERIFY(Exec(engine, "INSERT INTO a VALUES(2)"));
		QVERIFY(engine.FinishTransaction());
	}

	{
		imtbase::CThreadWorkScope workScope;
		QVERIFY(Exec(engine, "INSERT INTO a VALUES(100)"));
	}

	QCOMPARE(switched.GetSum(QStringLiteral("first")), 3);
	QCOMPARE(switched.GetSum(QStringLiteral("second")), 100);

	// Back to a database that was used before
	switched.Switch(QStringLiteral("first"));
	{
		imtbase::CThreadWorkScope workScope;
		QVERIFY(Exec(engine, "INSERT INTO a VALUES(4)"));
	}
	QCOMPARE(switched.GetSum(QStringLiteral("first")), 7);
	QCOMPARE(switched.GetSum(QStringLiteral("second")), 100);
}


// Such a thread keeps its connection until it ends: it must not stay at the previous database for ever
void CDatabaseConnectionPoolTest::ThreadWithoutAWorkFollowsTheSettings()
{
	CSwitchedEngine switched;
	imtdb::CDatabaseEngineComp& engine = switched.GetEngine();

	QSemaphore isDone;
	QSemaphore canContinue;
	bool isSaved = false;

	CThreads threads;
	threads.Start([&](){
		isSaved = Exec(engine, "INSERT INTO a VALUES(1)");
		isDone.release();
		canContinue.tryAcquire(1, 10000);
		isSaved = Exec(engine, "INSERT INTO a VALUES(100)") && isSaved;
	});

	QVERIFY(isDone.tryAcquire(1, 10000));
	switched.Switch(QStringLiteral("second"));
	canContinue.release();
	QVERIFY(threads.Wait());

	QVERIFY(isSaved);
	QCOMPARE(switched.GetSum(QStringLiteral("first")), 1);
	QCOMPARE(switched.GetSum(QStringLiteral("second")), 100);
}


// Without a work only the transaction holds the thread at the previous database: its connection is closed, not the one of the new database
void CDatabaseConnectionPoolTest::FailedCancelAfterAChangeOfSettingsClosesThePreviousConnection()
{
	CSwitchedEngine switched;
	imtdb::CDatabaseEngineComp& engine = switched.GetEngine();

	QSemaphore isBegun;
	QSemaphore canContinue;
	bool isCancelled = true;
	bool isRemoved = false;
	bool isNextSaved = false;
	QString name;
	QString nameAfterChange;

	CThreads threads;
	threads.Start([&](){
		engine.BeginTransaction();
		name = engine.GetConnectionName();
		isBegun.release();
		canContinue.tryAcquire(1, 10000);
		nameAfterChange = engine.GetConnectionName();

		// The transaction is ended behind the engine: SQLite refuses the rollback
		Exec(engine, "ROLLBACK");
		isCancelled = engine.CancelTransaction();
		isRemoved = !QSqlDatabase::contains(name);

		isNextSaved = Exec(engine, "INSERT INTO a VALUES(100)");
	});

	QVERIFY(isBegun.tryAcquire(1, 10000));
	switched.Switch(QStringLiteral("second"));
	canContinue.release();
	QVERIFY(threads.Wait());

	QVERIFY(!name.isEmpty());
	QCOMPARE(nameAfterChange, name);
	QVERIFY(!isCancelled);
	QVERIFY(isRemoved);
	QVERIFY(isNextSaved);
	QCOMPARE(switched.GetSum(QStringLiteral("second")), 100);
}


I_ADD_TEST(CDatabaseConnectionPoolTest);
