// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdb/CDatabaseConnectionPool.h>


// STL includes
#include <atomic>
#include <chrono>

// Qt includes
#include <QtCore/QCoreApplication>
#include <QtCore/QThread>
#include <QtSql/QSqlDriver>
#include <QtSql/QSqlQuery>

// ImtCore includes
#include <imtbase/CThreadWorkScope.h>


namespace imtdb
{


// A connection that was free for longer is checked before it is used: the server or the network can have closed it
constexpr qint64 s_checkAfterMs = 5000;


// public static methods

std::shared_ptr<CDatabaseConnectionPool> CDatabaseConnectionPool::GetPool(const QString& key, const QString& namePrefix, const Limits& limits)
{
	static std::mutex s_poolsMutex;
	static QHash<QString, std::weak_ptr<CDatabaseConnectionPool>> s_pools;

	std::lock_guard lock(s_poolsMutex);

	std::shared_ptr<CDatabaseConnectionPool> poolPtr = s_pools.value(key).lock();
	if (poolPtr == nullptr){
		poolPtr = std::make_shared<CDatabaseConnectionPool>(namePrefix, limits);
		s_pools.insert(key, poolPtr);
	}

	return poolPtr;
}


quint64 CDatabaseConnectionPool::GetNextNumber()
{
	static std::atomic<quint64> s_counter{0};

	return ++s_counter;
}


// public methods

CDatabaseConnectionPool::CDatabaseConnectionPool(const QString& namePrefix, const Limits& limits)
	:m_namePrefix(namePrefix),
	m_limits(limits)
{
	m_limits.maxConnections = qMax(1, m_limits.maxConnections);
	m_limits.idleTimeoutMs = qMax(0, m_limits.idleTimeoutMs);
	m_limits.waitTimeoutMs = qMax(0, m_limits.waitTimeoutMs);
}


CDatabaseConnectionPool::~CDatabaseConnectionPool()
{
	for (FreeConnection& connection : m_freeConnections){
		if (QCoreApplication::instance() != nullptr){
			Remove(connection);
		}
		else{
			// The drivers of Qt are gone with the application, the process ends
			new QSqlDatabase(std::move(connection.database));
		}
	}
}


QString CDatabaseConnectionPool::GetConnectionName() const
{
	return GetLease().connectionName;
}


CDatabaseConnectionPool::Lease CDatabaseConnectionPool::GetLease() const
{
	std::lock_guard lock(m_mutex);

	const auto found = m_leases.constFind(QThread::currentThreadId());

	return ((found != m_leases.cend()) && (found->threadPtr == QThread::currentThread())) ? *found : Lease();
}


bool CDatabaseConnectionPool::Acquire(bool& isNew)
{
	isNew = false;

	const Qt::HANDLE threadId = QThread::currentThreadId();
	const QThread* threadPtr = QThread::currentThread();
	const QCoreApplication* applicationPtr = QCoreApplication::instance();
	const bool isMainThread = (applicationPtr != nullptr) && (applicationPtr->thread() == threadPtr);

	std::unique_lock lock(m_mutex);

	const auto found = m_leases.constFind(threadId);
	if (found != m_leases.cend()){
		if (found->threadPtr == threadPtr){
			return true;
		}

		// The system has given the ID of an ended thread to this one
		const QString staleName = found->connectionName;
		m_leases.erase(found);
		lock.unlock();
		RemoveLeased(staleName);
		lock.lock();
	}

	const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(m_limits.waitTimeoutMs);

	while (true){
		if (!m_freeConnections.empty()){
			FreeConnection connection = std::move(m_freeConnections.back());
			m_freeConnections.pop_back();
			lock.unlock();

			const bool isUsable = TakeOver(connection);

			lock.lock();
			if (isUsable){
				m_leases.insert(threadId, CreateLease(connection.connectionName));
				isNew = true;

				return true;
			}

			--m_connectionCount;

			continue;
		}

		if (isMainThread || (m_connectionCount < m_limits.maxConnections)){
			++m_connectionCount;
			m_leases.insert(threadId, CreateLease(CreateConnectionName()));
			isNew = true;

			return true;
		}

		++m_waitingThreadCount;
		const bool isInTime = m_freeCondition.wait_until(lock, deadline, [this](){
			return !m_freeConnections.empty() || (m_connectionCount < m_limits.maxConnections);
		});
		--m_waitingThreadCount;

		if (!isInTime){
			return false;
		}
	}
}


bool CDatabaseConnectionPool::Release()
{
	const QString connectionName = GetConnectionName();
	if (connectionName.isEmpty()){
		return true;
	}

	bool isTransactionFinished = true;
	bool isClean = true;
	bool isKept = false;

	FreeConnection connection;
	connection.connectionName = connectionName;
	connection.database = QSqlDatabase::database(connectionName, false);
	if (connection.database.isOpen()){
		QSqlDriver* driverPtr = connection.database.driver();
		if (driverPtr->property(s_transactionProperty).toBool()){
			isTransactionFinished = false;

			// The next thread must not work inside of a transaction that could not be ended: such a connection is closed
			isClean = connection.database.rollback();
			driverPtr->setProperty(s_transactionProperty, false);
		}

#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
		// Without a thread it can be taken by any thread
		isKept = isClean && connection.database.moveToThread(nullptr);
#endif
	}

	if (!isKept){
		Remove(connection);
	}

	{
		std::lock_guard lock(m_mutex);

		m_leases.remove(QThread::currentThreadId());

		if (isKept && (m_connectionCount <= m_limits.maxConnections)){
			connection.freeTime.start();
			m_freeConnections.push_back(std::move(connection));
			isKept = false;
		}
		else{
			--m_connectionCount;
		}
	}

	m_freeCondition.notify_one();

	// The connection above the limit
	if (isKept){
		Remove(connection);
	}

	CloseExpired();

	return isTransactionFinished;
}


void CDatabaseConnectionPool::Discard()
{
	DiscardThread(QThread::currentThreadId(), QThread::currentThread());
}


void CDatabaseConnectionPool::DiscardThread(Qt::HANDLE threadId, const QThread* threadPtr)
{
	QString connectionName;
	{
		std::lock_guard lock(m_mutex);

		const auto found = m_leases.constFind(threadId);
		if ((found == m_leases.cend()) || (found->threadPtr != threadPtr)){
			return;
		}

		connectionName = found->connectionName;
		m_leases.erase(found);
	}

	RemoveLeased(connectionName);
}


void CDatabaseConnectionPool::CloseExpired()
{
	std::vector<FreeConnection> expired;
	{
		std::lock_guard lock(m_mutex);

		auto iter = m_freeConnections.begin();
		while ((iter != m_freeConnections.end()) && iter->freeTime.hasExpired(m_limits.idleTimeoutMs)){
			++iter;
		}

		std::move(m_freeConnections.begin(), iter, std::back_inserter(expired));
		m_freeConnections.erase(m_freeConnections.begin(), iter);
	}

	if (expired.empty()){
		return;
	}

	for (FreeConnection& connection : expired){
		Remove(connection);
	}

	{
		// Counted out after the closing: the server must not see more connections than the limit
		std::lock_guard lock(m_mutex);

		m_connectionCount -= int(expired.size());
	}

	m_freeCondition.notify_all();
}


CDatabaseConnectionPool::State CDatabaseConnectionPool::GetState() const
{
	std::lock_guard lock(m_mutex);

	State retVal;
	retVal.connectionCount = m_connectionCount;
	retVal.freeCount = int(m_freeConnections.size());
	retVal.waitingThreadCount = m_waitingThreadCount;

	return retVal;
}


CDatabaseConnectionPool::Limits CDatabaseConnectionPool::GetLimits() const
{
	return m_limits;
}


// private methods

QString CDatabaseConnectionPool::CreateConnectionName() const
{
	// Unique in the process: the names of all connections are in one list of Qt
	static std::atomic<quint64> s_counter{0};

	return m_namePrefix + QStringLiteral(" - %1").arg(++s_counter);
}


void CDatabaseConnectionPool::RemoveLeased(const QString& connectionName)
{
	QSqlDatabase::removeDatabase(connectionName);

	{
		std::lock_guard lock(m_mutex);

		--m_connectionCount;
	}

	m_freeCondition.notify_one();
}


// private static methods

CDatabaseConnectionPool::Lease CDatabaseConnectionPool::CreateLease(const QString& connectionName)
{
	Lease retVal;
	retVal.connectionName = connectionName;
	retVal.threadPtr = QThread::currentThread();
	retVal.number = GetNextNumber();
	retVal.isOfWork = imtbase::CThreadWorkScope::IsActive();

	return retVal;
}


bool CDatabaseConnectionPool::TakeOver(FreeConnection& connection)
{
	bool isUsable = false;

#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
	isUsable = connection.database.moveToThread(QThread::currentThread());
	if (isUsable && connection.freeTime.hasExpired(s_checkAfterMs)){
		QSqlQuery query(connection.database);
		isUsable = query.exec(QStringLiteral("SELECT 1"));
	}
#endif

	if (!isUsable){
		Remove(connection);
	}

	return isUsable;
}


void CDatabaseConnectionPool::Remove(FreeConnection& connection)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
	if (connection.database.isValid() && (connection.database.driver()->thread() == nullptr)){
		connection.database.moveToThread(QThread::currentThread());
	}
#endif

	connection.database.close();
	connection.database = QSqlDatabase();

	QSqlDatabase::removeDatabase(connection.connectionName);
}


} // namespace imtdb
