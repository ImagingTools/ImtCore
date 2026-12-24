// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtsettings/CScriptedSchedulerParamsComp.h>


// Qt includes
#include <QtCore/QJsonObject>
#include <QtCore/QMutexLocker>

// ACF includes
#include <iser/CArchiveTag.h>
#include <iser/IArchive.h>


namespace imtsettings
{


namespace
{


/// The start time in the settings file of the schema
const QString s_fileTimeFormat = QStringLiteral("yyyy-MM-ddTHH:mm");

/// The start time of imtapp::CSchedulerParams (ACF serialization, attribute of the component)
const QString s_legacyTimeFormat = QStringLiteral("dd-MM-yyyy HH:mm");


} // namespace


// public methods

// reimplemented (imtapp::ISchedulerParams)

const QDateTime& CScriptedSchedulerParamsComp::GetStartTime() const
{
	QDateTime startTime;
	int interval = 0;
	CalculateSchedule(startTime, interval);

	QMutexLocker locker(&m_startTimeMutex);

	// Assigned only when it changes: a reference given before stays valid as long as the start time is the same
	if (startTime != m_startTime){
		m_startTime = startTime;
	}

	return m_startTime;
}


void CScriptedSchedulerParamsComp::SetStartTime(const QDateTime& startTime)
{
	QDateTime currentStartTime;
	int interval = 0;
	CalculateSchedule(currentStartTime, interval);

	SetSchedule(startTime, interval);
}


int CScriptedSchedulerParamsComp::GetInterval() const
{
	QDateTime startTime;
	int interval = 0;
	CalculateSchedule(startTime, interval);

	return interval;
}


void CScriptedSchedulerParamsComp::SetInterval(int interval)
{
	QDateTime startTime;
	int currentInterval = 0;
	CalculateSchedule(startTime, currentInterval);

	SetSchedule(startTime, interval);
}


// reimplemented (iser::ISerializable)

bool CScriptedSchedulerParamsComp::Serialize(iser::IArchive& archive)
{
	// The tags of imtapp::CSchedulerParams
	static iser::CArchiveTag intervalTag("Interval", "Interval", iser::CArchiveTag::TT_LEAF);
	static iser::CArchiveTag startTimeTag("StartTime", "Start time", iser::CArchiveTag::TT_LEAF);

	QDateTime startTime;
	int interval = 0;
	if (archive.IsStoring()){
		CalculateSchedule(startTime, interval);
	}

	QString startTimeText = startTime.toString(s_legacyTimeFormat);

	bool retVal = archive.BeginTag(intervalTag);
	retVal = retVal && archive.Process(interval);
	retVal = retVal && archive.EndTag(intervalTag);

	retVal = retVal && archive.BeginTag(startTimeTag);
	retVal = retVal && archive.Process(startTimeText);
	retVal = retVal && archive.EndTag(startTimeTag);

	return retVal;
}


// reimplemented (istd::IChangeable)

bool CScriptedSchedulerParamsComp::CopyFrom(const istd::IChangeable& object, CompatibilityMode /*mode*/)
{
	const imtapp::ISchedulerParams* schedulerParamsPtr = dynamic_cast<const imtapp::ISchedulerParams*>(&object);
	if (schedulerParamsPtr == nullptr){
		return false;
	}

	return SetSchedule(schedulerParamsPtr->GetStartTime(), schedulerParamsPtr->GetInterval());
}


// protected methods

bool CScriptedSchedulerParamsComp::SetSchedule(const QDateTime& startTime, int interval)
{
	QDateTime currentStartTime;
	int currentInterval = 0;
	CalculateSchedule(currentStartTime, currentInterval);

	// To the minute, as the settings keep it; the same schedule is not set again, also without the settings
	const QString startTimeText = startTime.isValid() ? startTime.toString(s_fileTimeFormat) : QString();
	const QString currentStartTimeText = currentStartTime.isValid() ? currentStartTime.toString(s_fileTimeFormat) : QString();
	if ((startTimeText == currentStartTimeText) && (interval == currentInterval)){
		return true;
	}

	QJsonObject schedule;
	schedule.insert(QStringLiteral("startTime"), startTimeText);
	schedule.insert(QStringLiteral("interval"), interval);

	return SetSettingsValue(schedule);
}


void CScriptedSchedulerParamsComp::CalculateSchedule(QDateTime& startTime, int& interval) const
{
	const QJsonValue value = GetSettingsValue();
	if (value.isObject()){
		const QJsonObject schedule = value.toObject();
		startTime = QDateTime::fromString(schedule.value(QStringLiteral("startTime")).toString(), s_fileTimeFormat);
		interval = schedule.value(QStringLiteral("interval")).toInt();

		return;
	}

	startTime = QDateTime::fromString(*m_defaultStartTimeAttrPtr, s_legacyTimeFormat);
	interval = *m_defaultIntervalAttrPtr;
}


} // namespace imtsettings


