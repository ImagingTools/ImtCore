// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <atomic>

// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QList>
#include <QtCore/QMutex>
#include <QtCore/QMutexLocker>
#include <QtCore/QThread>
#include <QtCore/QTimeZone>

// ACF includes
#include <icomp/CComponentBase.h>

// ImtCore includes
#include <imtcache/ICacheTableBuilder.h>
#include <imtcache/Test/CSimDuckConnectionProvider.h>


/**
	Table builder that fails as many calls as \c failuresLeft says, then creates its table and succeeds.
	Each call lasts \c runDelayMs milliseconds, so a test can ask for an update while one is running.
	It keeps the time of each call.
*/
class CSimTableBuilderComp: public icomp::CComponentBase, virtual public imtcache::ICacheTableBuilder
{
public:
	using BaseClass = icomp::CComponentBase;

	I_BEGIN_COMPONENT(CSimTableBuilderComp)
		I_REGISTER_INTERFACE(imtcache::ICacheTableBuilder)
	I_END_COMPONENT;

	QList<qint64> GetCallTimes() const
	{
		QMutexLocker locker(&m_mutex);

		return m_callTimes;
	}

	// reimplemented (imtcache::ICacheTableBuilder)
	virtual QString GetCacheTableName() const override
	{
		return QStringLiteral("SimTable");
	}

	virtual QStringList GetRequiredCacheTables() const override
	{
		return QStringList();
	}

	virtual BuildResult Rebuild(imtduckdb::IDuckConnection& connection) const override
	{
		++rebuildCount;

		return Run(connection, true);
	}

	virtual BuildResult ApplyChanges(imtduckdb::IDuckConnection& connection, const QDateTime& /*lastSourceUpdateTime*/) const override
	{
		++applyCount;

		return Run(connection, false);
	}

	mutable std::atomic<int> failuresLeft{0};
	mutable std::atomic<int> runDelayMs{0};
	mutable std::atomic<int> rebuildCount{0};
	mutable std::atomic<int> applyCount{0};

private:
	BuildResult Run(imtduckdb::IDuckConnection& connection, bool isFullRebuild) const
	{
		{
			QMutexLocker locker(&m_mutex);
			m_callTimes.append(QDateTime::currentMSecsSinceEpoch());
		}

		if (runDelayMs > 0){
			QThread::msleep(static_cast<unsigned long>(runDelayMs.load()));
		}

		BuildResult retVal;
		retVal.wasFullRebuild = isFullRebuild;

		if (failuresLeft > 0){
			--failuresLeft;
			retVal.errorMessage = QStringLiteral("Simulated failure");

			return retVal;
		}

		/**
			The cache builder applies changes only on top of a table that exists.
		*/
		connection.ExecSqlQuery(QByteArrayLiteral(R"(CREATE TABLE IF NOT EXISTS "SimTable" ("Id" INTEGER))"));

		retVal.isOk = true;
		retVal.lastSourceUpdateTime = QDateTime(QDate(2026, 1, 1), QTime(0, 0), QTimeZone::utc());

		return retVal;
	}

private:
	mutable QMutex m_mutex;
	mutable QList<qint64> m_callTimes;
};


class CSimConnectionProviderComp:
			public icomp::CComponentBase,
			public CSimDuckConnectionProvider
{
public:
	using BaseClass = icomp::CComponentBase;

	I_BEGIN_COMPONENT(CSimConnectionProviderComp)
		I_REGISTER_INTERFACE(imtduckdb::IDuckConnectionProvider)
	I_END_COMPONENT;
};

