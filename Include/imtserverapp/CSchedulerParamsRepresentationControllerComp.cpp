// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtserverapp/CSchedulerParamsRepresentationControllerComp.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/Settings.h>


// ImtCore includes
#include <imtapp/CSchedulerParams.h>
#include <imtapp/ISchedulerParams.h>


namespace imtserverapp
{


// protected methods

// reimplemented (imtserverapp::TJsonRepresentationControllerWrap<sdl::V1_0::imtbase::CSchedulerParam>)

QByteArray CSchedulerParamsRepresentationControllerComp::GetTypeId() const
{
	return sdl::V1_0::imtbase::CParamTypeIds::ParamTypeIdsFields::SchedulerParam.toUtf8();
}


bool CSchedulerParamsRepresentationControllerComp::IsModelSupported(const istd::IChangeable &dataModel) const
{
	const imtapp::ISchedulerParams* schedulerParamsPtr = dynamic_cast<const imtapp::ISchedulerParams*>(&dataModel);

	return schedulerParamsPtr != nullptr;
}


bool CSchedulerParamsRepresentationControllerComp::GetSdlRepresentationFromDataModel(
			sdl::V1_0::imtbase::CSchedulerParam& sdlRepresentation,
			const istd::IChangeable& dataModel,
			const iprm::IParamsSet* /*paramsPtr*/) const
{
	const imtapp::ISchedulerParams* schedulerParamsPtr = dynamic_cast<const imtapp::ISchedulerParams*>(&dataModel);
	Q_ASSERT(schedulerParamsPtr != nullptr);
	if (schedulerParamsPtr == nullptr){
		return false;
	}

	sdlRepresentation.interval = schedulerParamsPtr->GetInterval();

	QDateTime startTime = schedulerParamsPtr->GetStartTime();

	const QString format = m_dateFormatAttrPtr.IsValid() ? *m_dateFormatAttrPtr : QStringLiteral("dd-MM-yyyy HH:mm");
	sdlRepresentation.startTime = startTime.toString(format);

	return true;
}


bool CSchedulerParamsRepresentationControllerComp::GetDataModelFromSdlRepresentation(
			istd::IChangeable& dataModel,
			const sdl::V1_0::imtbase::CSchedulerParam& sdlRepresentation) const
{
	imtapp::ISchedulerParams* schedulerParamsPtr = dynamic_cast<imtapp::ISchedulerParams*>(&dataModel);
	Q_ASSERT(schedulerParamsPtr != nullptr);
	if (schedulerParamsPtr == nullptr){
		return false;
	}

	if (!sdlRepresentation.interval || !sdlRepresentation.startTime){
		return false;
	}

	const int interval = *sdlRepresentation.interval;

	const QString format = m_dateFormatAttrPtr.IsValid() ? *m_dateFormatAttrPtr : QStringLiteral("dd-MM-yyyy HH:mm");
	const QDateTime startDateTime = QDateTime::fromString(*sdlRepresentation.startTime, format);

	// The start time and the interval together, and a refusal passed on: a model checking the schedule (e.g.
	// imtsettings::CScriptedSchedulerParamsComp, whose schema refuses an interval without a start time) refuses it in
	// CopyFrom(). Strict: the copy by the archive of a model component (iser::TCopySerializedWrap) would else take the
	// place of a refusal
	imtapp::CSchedulerParams sourceSchedule;
	sourceSchedule.SetStartTime(startDateTime);
	sourceSchedule.SetInterval(interval);
	if (dataModel.CopyFrom(sourceSchedule, istd::IChangeable::CM_STRICT)){
		return true;
	}

	// A model copying only from its own type: the schedule is refused if it is not taken, and the previous one is
	// set again, so that no half of the change is kept
	const QDateTime previousStartTime = schedulerParamsPtr->GetStartTime();
	const int previousInterval = schedulerParamsPtr->GetInterval();

	schedulerParamsPtr->SetInterval(interval);
	schedulerParamsPtr->SetStartTime(startDateTime);
	if ((schedulerParamsPtr->GetInterval() == interval) && (schedulerParamsPtr->GetStartTime() == startDateTime)){
		return true;
	}

	schedulerParamsPtr->SetInterval(previousInterval);
	schedulerParamsPtr->SetStartTime(previousStartTime);

	return false;
}


bool CSchedulerParamsRepresentationControllerComp::CheckSdlRepresentation(
			const sdl::V1_0::imtbase::CSchedulerParam& sdlRepresentation,
			const istd::IChangeable& /*dataModel*/,
			QString& errorMessage,
			const iprm::IParamsSet* paramsPtr) const
{
	if (!sdlRepresentation.interval || !sdlRepresentation.startTime){
		errorMessage = TranslateMessage(QT_TRANSLATE_NOOP("SettingsValidation", "The interval or the start time is missing"), paramsPtr);

		return false;
	}

	// 0 and an empty start time are the defaults of SchedulerParams, so a page that was not edited can be saved again
	if (*sdlRepresentation.interval < 0){
		errorMessage = TranslateMessage(QT_TRANSLATE_NOOP("SettingsValidation", "The interval must not be negative"), paramsPtr);

		return false;
	}

	const QString format = m_dateFormatAttrPtr.IsValid() ? *m_dateFormatAttrPtr : QStringLiteral("dd-MM-yyyy HH:mm");
	const QString startTime = *sdlRepresentation.startTime;
	if (!startTime.isEmpty() && !QDateTime::fromString(startTime, format).isValid()){
		errorMessage = TranslateMessage(QT_TRANSLATE_NOOP("SettingsValidation", "The start time '%1' does not match the format %2"), paramsPtr).arg(startTime, format);

		return false;
	}

	return true;
}


const iqt::ITranslationManager* CSchedulerParamsRepresentationControllerComp::GetTranslationManager() const
{
	return m_translationManagerCompPtr.GetPtr();
}


} // namespace imtserverapp


