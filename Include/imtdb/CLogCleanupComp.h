// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <atomic>

// Qt includes
#include <QtCore/QFutureWatcher>
#include <QtCore/QTimer>

// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ACF-Solutions includes
#include <imeas/INumericValue.h>

// ImtCore includes
#include <imtdb/IDatabaseEngine.h>


namespace imtdb
{


/**
	Defaults of the log cleanup settings, used when a setting is not given.
*/
namespace LogCleanupDefaults
{

const int CHECK_PERIOD_HOURS = 24;
const int LOG_DURATION_DAYS = 365;
const int MIN_RECORD_COUNT = 1000;
const int MAX_RECORD_COUNT = 100000;

} // namespace LogCleanupDefaults


/**
	Removes the oldest records of a log table periodically.

	A check counts the records and removes the oldest ones when:
	- there are more records than the maximum count: down to the maximum count;
	- the time between the first and the last record exceeds the log duration: the records older than the last record
	  minus the log duration.
	Nothing is removed below the minimum count of records.

	The records are deleted from the table, not disabled like the collection removes them, so their space is reused.
	The check runs in a worker thread, in batches, to keep the writing of the log going.
*/
class CLogCleanupComp:
			public QObject,
			public ilog::CLoggerComponentBase
{
	Q_OBJECT
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CLogCleanupComp);
		I_ASSIGN(m_databaseEngineCompPtr, "DatabaseEngine", "Engine of the log database", true, "DatabaseEngine");
		I_ASSIGN(m_tableNameAttrPtr, "TableName", "Table of the log records", true, "Messages");
		I_ASSIGN(m_checkPeriodParamCompPtr, "CheckPeriodParam", "Period of the check in hours, a setting; 24 when unset", false, "CheckPeriodParam");
		I_ASSIGN(m_logDurationParamCompPtr, "LogDurationParam", "Allowed time between the first and the last record in days, a setting; 365 when unset", false, "LogDurationParam");
		I_ASSIGN(m_minRecordCountParamCompPtr, "MinRecordCountParam", "Count of records that is never removed, a setting; 1000 when unset", false, "MinRecordCountParam");
		I_ASSIGN(m_maxRecordCountParamCompPtr, "MaxRecordCountParam", "Count of records above which the oldest are removed, a setting; 100000 when unset", false, "MaxRecordCountParam");
	I_END_COMPONENT;

	CLogCleanupComp();

	/**
		Count of the oldest records to remove from recordCount records, expiredCount of them older than the log duration.
	*/
	static qint64 GetRemoveCount(qint64 recordCount, qint64 expiredCount, qint64 minRecordCount, qint64 maxRecordCount);

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

private:
	struct CleanupLimits
	{
		int checkPeriodHours = LogCleanupDefaults::CHECK_PERIOD_HOURS;
		int logDurationDays = LogCleanupDefaults::LOG_DURATION_DAYS;
		qint64 minRecordCount = LogCleanupDefaults::MIN_RECORD_COUNT;
		qint64 maxRecordCount = LogCleanupDefaults::MAX_RECORD_COUNT;
	};

	CleanupLimits GetCleanupLimits() const;
	void Cleanup(const CleanupLimits& limits);
	bool QueryValue(const QString& query, const QVariantMap& bindValues, QVariant& value) const;

	/**
		Value of a setting, or the fallback if the setting is not given.
	*/
	static qint64 GetSettingValue(const imeas::INumericValue* paramPtr, qint64 fallback, qint64 minValue, qint64 maxValue);

private Q_SLOTS:
	void OnTimeout();
	void OnCleanupFinished();

private:
	I_REF(imtdb::IDatabaseEngine, m_databaseEngineCompPtr);
	I_ATTR(QByteArray, m_tableNameAttrPtr);
	I_REF(imeas::INumericValue, m_checkPeriodParamCompPtr);
	I_REF(imeas::INumericValue, m_logDurationParamCompPtr);
	I_REF(imeas::INumericValue, m_minRecordCountParamCompPtr);
	I_REF(imeas::INumericValue, m_maxRecordCountParamCompPtr);

	QTimer m_timer;
	QFutureWatcher<void> m_cleanupWatcher;
	std::atomic<bool> m_isStopRequested;
};


} // namespace imtdb


