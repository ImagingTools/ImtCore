// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QMutex>
#include <QtCore/QString>

// ImtCore includes
#include <imtapp/ISchedulerParams.h>
#include <imtsettings/CScriptedParamCompBase.h>


namespace imtsettings
{


/**
	A parameter of the type schedule of the settings described by a schema (IScriptedSettings), as an
	imtapp::ISchedulerParams: a replacement of imtapp::CSchedulerParamsComp (ImtAppPck/SchedulerParams) for the
	components using the schedule (e.g. the automatic backup of a database) and for the representation controller of
	the GUI of the settings (SchedulerParam).

	The settings file of the schema keeps {"startTime": "yyyy-MM-ddTHH:mm", "interval": <seconds>}. The start time and
	the interval are changed together: a change of one keeps the other one. A schedule with an interval needs a start
	time (the schema refuses it else).

	For a settings file of the ACF serialization holding the parameter it is stored with the tags of
	imtapp::CSchedulerParams (Interval, StartTime as dd-MM-yyyy HH:mm): an older version of the application reads it
	with its SchedulerParams. A value read from such a file is ignored.
	\ingroup Settings
*/
class CScriptedSchedulerParamsComp:
			public CScriptedParamCompBase,
			virtual public imtapp::ISchedulerParams
{
public:
	typedef CScriptedParamCompBase BaseClass;

	I_BEGIN_COMPONENT(CScriptedSchedulerParamsComp);
		I_REGISTER_INTERFACE(imtapp::ISchedulerParams);
		I_REGISTER_INTERFACE(iser::IObject);
		I_REGISTER_INTERFACE(iser::ISerializable);
		I_REGISTER_INTERFACE(istd::IChangeable);
		I_ASSIGN(m_defaultStartTimeAttrPtr, "DefaultStartTime", "Start time when the settings are not available, as dd-MM-yyyy HH:mm", true, "");
		I_ASSIGN(m_defaultIntervalAttrPtr, "DefaultInterval", "Interval (in seconds) when the settings are not available; 0 - off", true, 0);
	I_END_COMPONENT;

	// reimplemented (imtapp::ISchedulerParams)
	virtual const QDateTime& GetStartTime() const override;
	virtual void SetStartTime(const QDateTime& startTime) override;
	virtual int GetInterval() const override;
	virtual void SetInterval(int interval) override;

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;

	// reimplemented (istd::IChangeable)
	virtual bool CopyFrom(const istd::IChangeable& object, CompatibilityMode mode = CM_WITHOUT_REFS) override;

protected:
	/**
		Set the schedule in the settings.
		\return False if the schedule is refused by the schema or the settings are not available.
	*/
	bool SetSchedule(const QDateTime& startTime, int interval);

	/// The schedule of the settings, else the defaults
	void CalculateSchedule(QDateTime& startTime, int& interval) const;

private:
	I_ATTR(QString, m_defaultStartTimeAttrPtr);
	I_ATTR(int, m_defaultIntervalAttrPtr);

	/// The last start time given by GetStartTime(): it returns a reference
	mutable QDateTime m_startTime;
	mutable QMutex m_startTimeMutex;
};


} // namespace imtsettings


