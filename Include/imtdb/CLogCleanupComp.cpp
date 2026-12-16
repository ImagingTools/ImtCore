// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdb/CLogCleanupComp.h>


// STL includes
#include <limits>

// Qt includes
#include <QtCore/QDateTime>
#include <QtConcurrent/QtConcurrent>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>


namespace imtdb
{


namespace
{

// The first check waits for the start of the application to finish
const int FIRST_CHECK_DELAY_MS = 60 * 1000;

// Each batch holds the write lock of the database shortly, so the log can be written between the batches
const qint64 DELETE_BATCH_SIZE = 5000;

const qint64 MAX_RECORD_COUNT_SETTING = 100000000;

} // anonymous namespace


// public methods

CLogCleanupComp::CLogCleanupComp()
	:m_isStopRequested(false)
{
}


qint64 CLogCleanupComp::GetRemoveCount(qint64 recordCount, qint64 expiredCount, qint64 minRecordCount, qint64 maxRecordCount)
{
	if (recordCount <= minRecordCount){
		return 0;
	}

	const qint64 removeCount = qMax(recordCount - maxRecordCount, expiredCount);

	return qBound<qint64>(0, removeCount, recordCount - minRecordCount);
}


// protected methods

// reimplemented (icomp::CComponentBase)

void CLogCleanupComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	m_timer.setSingleShot(true);

	connect(&m_timer, &QTimer::timeout, this, &CLogCleanupComp::OnTimeout);
	connect(&m_cleanupWatcher, &QFutureWatcher<void>::finished, this, &CLogCleanupComp::OnCleanupFinished);

	m_timer.start(FIRST_CHECK_DELAY_MS);
}


void CLogCleanupComp::OnComponentDestroyed()
{
	m_timer.stop();
	m_cleanupWatcher.disconnect(this);

	m_isStopRequested = true;
	m_cleanupWatcher.waitForFinished();

	BaseClass::OnComponentDestroyed();
}


// private methods

CLogCleanupComp::CleanupLimits CLogCleanupComp::GetCleanupLimits() const
{
	CleanupLimits retVal;

	retVal.checkPeriodHours = int(GetSettingValue(m_checkPeriodParamCompPtr.GetPtr(), LogCleanupDefaults::CHECK_PERIOD_HOURS, 1, 24 * 365));
	retVal.logDurationDays = int(GetSettingValue(m_logDurationParamCompPtr.GetPtr(), LogCleanupDefaults::LOG_DURATION_DAYS, 1, 365 * 100));
	retVal.minRecordCount = GetSettingValue(m_minRecordCountParamCompPtr.GetPtr(), LogCleanupDefaults::MIN_RECORD_COUNT, 0, MAX_RECORD_COUNT_SETTING);
	retVal.maxRecordCount = GetSettingValue(m_maxRecordCountParamCompPtr.GetPtr(), LogCleanupDefaults::MAX_RECORD_COUNT, 1, MAX_RECORD_COUNT_SETTING);

	return retVal;
}


void CLogCleanupComp::Cleanup(const CleanupLimits& limits)
{
	const QString tableName = QString::fromUtf8(*m_tableNameAttrPtr);

	QVariant value;
	if (!QueryValue(QStringLiteral(R"(SELECT COUNT(*) FROM "%1")").arg(tableName), QVariantMap(), value)){
		return;
	}

	const qint64 recordCount = value.toLongLong();
	if (recordCount <= limits.minRecordCount){
		return;
	}

	qint64 expiredCount = 0;

	QVariant firstTimeStamp;
	QVariant lastTimeStamp;
	if (		QueryValue(QStringLiteral(R"(SELECT MIN("TimeStamp") FROM "%1")").arg(tableName), QVariantMap(), firstTimeStamp)
				&& QueryValue(QStringLiteral(R"(SELECT MAX("TimeStamp") FROM "%1")").arg(tableName), QVariantMap(), lastTimeStamp)){
		const QDateTime firstTime = QDateTime::fromString(firstTimeStamp.toString(), Qt::ISODateWithMs);
		const QDateTime lastTime = QDateTime::fromString(lastTimeStamp.toString(), Qt::ISODateWithMs);

		if (firstTime.isValid() && lastTime.isValid() && firstTime.addDays(limits.logDurationDays) < lastTime){
			// The time stamps are ISO texts in UTC, so they compare as texts in the order of time
			const QVariantMap bindValues({{QStringLiteral(":threshold"), lastTime.addDays(-limits.logDurationDays).toString(Qt::ISODateWithMs)}});

			QVariant expiredValue;
			if (QueryValue(QStringLiteral(R"(SELECT COUNT(*) FROM "%1" WHERE "TimeStamp" < :threshold)").arg(tableName), bindValues, expiredValue)){
				expiredCount = expiredValue.toLongLong();
			}
		}
	}

	const qint64 removeCount = GetRemoveCount(recordCount, expiredCount, limits.minRecordCount, limits.maxRecordCount);

	const QByteArray deleteQuery = QStringLiteral(R"(DELETE FROM "%1" WHERE "Id" IN (SELECT "Id" FROM "%1" ORDER BY "TimeStamp" ASC LIMIT :count))")
				.arg(tableName).toUtf8();

	qint64 removedCount = 0;
	while (removedCount < removeCount && !m_isStopRequested){
		const qint64 batchSize = qMin(DELETE_BATCH_SIZE, removeCount - removedCount);

		QSqlError sqlError;
		m_databaseEngineCompPtr->ExecSqlQuery(deleteQuery, QVariantMap({{QStringLiteral(":count"), batchSize}}), &sqlError);
		if (sqlError.type() != QSqlError::NoError){
			SendErrorMessage(0, QStringLiteral("Unable to remove old log records. Error: %1").arg(sqlError.text()), "CLogCleanupComp");

			break;
		}

		removedCount += batchSize;
	}

	if (removedCount > 0){
		SendInfoMessage(0, QStringLiteral("%1 old log records were removed").arg(removedCount), "CLogCleanupComp");
	}
}


bool CLogCleanupComp::QueryValue(const QString& query, const QVariantMap& bindValues, QVariant& value) const
{
	QSqlError sqlError;
	QSqlQuery sqlQuery = m_databaseEngineCompPtr->ExecSqlQuery(query.toUtf8(), bindValues, &sqlError, true);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, QStringLiteral("Unable to check the log records. Error: %1").arg(sqlError.text()), "CLogCleanupComp");

		return false;
	}

	if (!sqlQuery.next()){
		return false;
	}

	value = sqlQuery.value(0);

	return true;
}


qint64 CLogCleanupComp::GetSettingValue(const imeas::INumericValue* paramPtr, qint64 fallback, qint64 minValue, qint64 maxValue)
{
	if (paramPtr == nullptr){
		return fallback;
	}

	const imath::CVarVector values = paramPtr->GetValues();
	if (values.GetElementsCount() < 1){
		return fallback;
	}

	return qBound(minValue, qint64(qRound64(values[0])), maxValue);
}


// private slots

void CLogCleanupComp::OnTimeout()
{
	if (!m_databaseEngineCompPtr.IsValid()){
		return;
	}

	const CleanupLimits limits = GetCleanupLimits();

	m_cleanupWatcher.setFuture(QtConcurrent::run([this, limits](){
		Cleanup(limits);
	}));
}


void CLogCleanupComp::OnCleanupFinished()
{
	const qint64 checkPeriodMs = qint64(GetCleanupLimits().checkPeriodHours) * 60 * 60 * 1000;

	// QTimer takes the interval as int
	m_timer.start(int(qMin<qint64>(checkPeriodMs, std::numeric_limits<int>::max())));
}


} // namespace imtdb


