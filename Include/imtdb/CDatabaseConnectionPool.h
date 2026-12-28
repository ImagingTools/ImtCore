// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <condition_variable>
#include <memory>
#include <mutex>
#include <vector>

// Qt includes
#include <QtCore/QElapsedTimer>
#include <QtCore/QHash>
#include <QtCore/QString>
#include <QtSql/QSqlDatabase>


class QThread;


namespace imtdb
{


/**
	Connections to one database that are shared by the threads of the process.
	A thread takes a connection for its work and gives it back at the end of the work, so the number of the connections depends on the number
	of the works that run at the same time, not on the number of the threads or of the connected users.

	The pool gives a thread the name of the connection (see QSqlDatabase::database()) and does not open it: the caller opens a connection
	that is not open. A free connection stays open for the next thread, it is closed when nobody has needed it for \c idleTimeoutMs.

	A connection must have no living QSqlQuery when it is given back: Qt does not notice it. Therefore it is given back only at the end of
	a whole work (see imtbase::CThreadWorkScope) or of the thread.

	The connections can be moved between the threads since Qt 6.8. With an older Qt a connection is closed when it is given back: their
	number is limited, but every work opens a connection of its own.
*/
class CDatabaseConnectionPool
{
public:
	struct Limits
	{
		/// The biggest number of the connections. The main thread gets a connection above it, because it must not wait.
		int maxConnections = 25;
		/// A free connection is closed after this time.
		int idleTimeoutMs = 60000;
		/// How long a thread waits for a free connection.
		int waitTimeoutMs = 10000;
	};

	struct State
	{
		int connectionCount = 0;
		int freeCount = 0;
		int waitingThreadCount = 0;
	};

	/**
		The connection that a thread has now.
	*/
	struct Lease
	{
		QString connectionName;
		const QThread* threadPtr = nullptr;
		/// See GetNextNumber().
		quint64 number = 0;
		/// It was taken inside of a work (see imtbase::CThreadWorkScope), so it is given back at the end of this work.
		bool isOfWork = false;
	};

	/**
		Get the pool of a database, the same for all users with the same \a key while one of them keeps it.
		\param key			Everything that makes the connections different: the driver, the server, the database, the user, the options.
		\param namePrefix	The beginning of the names of the connections.
	*/
	static std::shared_ptr<CDatabaseConnectionPool> GetPool(const QString& key, const QString& namePrefix, const Limits& limits);

	CDatabaseConnectionPool(const QString& namePrefix, const Limits& limits);
	~CDatabaseConnectionPool();

	CDatabaseConnectionPool(const CDatabaseConnectionPool&) = delete;
	CDatabaseConnectionPool& operator=(const CDatabaseConnectionPool&) = delete;

	/**
		The name of the connection that the current thread has, empty if it has none.
	*/
	QString GetConnectionName() const;

	/**
		The connection of the current thread with its details, without a name if it has none.
	*/
	Lease GetLease() const;

	/**
		Every lease gets a number that is greater than the ones given before in the process: it tells what was earlier, the lease or
		another event that has taken a number.
	*/
	static quint64 GetNextNumber();

	/**
		Give the current thread a connection. It waits while all connections are in use.
		\param isNew	Set to whether the thread had no connection before: the caller has to give it back.
		\return	\c false if no connection has become free in time.
	*/
	bool Acquire(bool& isNew);

	/**
		Give back the connection of the current thread. A transaction that is still open is rolled back.
		\return	\c false if there was an open transaction: somebody has forgotten to finish it.
	*/
	bool Release();

	/**
		Remove the connection of the current thread: it cannot be used any more.
	*/
	void Discard();

	/**
		Remove the connection of a thread that has ended, from any thread.
	*/
	void DiscardThread(Qt::HANDLE threadId, const QThread* threadPtr);

	/**
		Close the free connections that are not needed for longer than the idle timeout.
	*/
	void CloseExpired();

	State GetState() const;
	Limits GetLimits() const;

	/// The property of the driver that tells whether a transaction of the engine is open on the connection.
	static constexpr const char* s_transactionProperty = "imtdbTransactionActive";

private:
	struct FreeConnection
	{
		QString connectionName;
		// The only object of the connection apart from the one of Qt: otherwise it cannot be moved to another thread
		QSqlDatabase database;
		QElapsedTimer freeTime;
	};

	QString CreateConnectionName() const;

	/// The lease of a connection that the current thread gets now.
	static Lease CreateLease(const QString& connectionName);

	/**
		Move a free connection to the current thread and check that it is alive.
		\return	\c false if it cannot be used, then it is removed.
	*/
	static bool TakeOver(FreeConnection& connection);
	static void Remove(FreeConnection& connection);

	/// Remove a connection of the pool that nobody uses and let another thread have its place.
	void RemoveLeased(const QString& connectionName);

private:
	const QString m_namePrefix;
	Limits m_limits;

	mutable std::mutex m_mutex;
	std::condition_variable m_freeCondition;
	QHash<Qt::HANDLE, Lease> m_leases;
	// The last one is used first, so the ones that are not needed get old
	std::vector<FreeConnection> m_freeConnections;
	int m_connectionCount = 0;
	int m_waitingThreadCount = 0;
};


} // namespace imtdb
