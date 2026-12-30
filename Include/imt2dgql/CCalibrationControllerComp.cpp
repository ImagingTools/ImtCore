// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imt2dgql/CCalibrationControllerComp.h>


// STL includes
#include <algorithm>

// Qt includes
#include <QtCore/QMutexLocker>

// ImtCore includes
#include <imt2d/CGeometryConverters.h>
#include <GeneratedFiles/imt2dsdl/SDL/1.0/CPP/Calibration.h>
#include <GeneratedFiles/imt2dsdl/SDL/1.0/CPP/Geometry.h>


namespace imt2dgql
{


// protected methods

// reimplemented (sdl::V1_0::imt2d::CCalibrationMeasurementGqlHandlerCompBase)

sdl::V1_0::imt2d::CCalibration2d CCalibrationControllerComp::OnGetCalibration(
			const sdl::V1_0::imt2d::CGetCalibrationGqlRequest& getCalibrationRequest,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& errorMessage) const
{
	sdl::V1_0::imt2d::CCalibration2d response;

	const sdl::V1_0::imt2d::GetCalibrationRequestArguments arguments = getCalibrationRequest.GetRequestedArguments();
	if (!arguments.input || !arguments.input->calibrationId){
		errorMessage = QStringLiteral("Calibration ID is missing");

		return response;
	}

	const QByteArray calibrationId = *arguments.input->calibrationId;

	int lutGridStep = m_lutGridStepAttrPtr.IsValid() ? *m_lutGridStepAttrPtr : imt2d::CCalibrationConverters::DefaultLutGridStep;
	if (arguments.input->lutGridStep){
		lutGridStep = *arguments.input->lutGridStep;
	}

	if (lutGridStep < 1){
		errorMessage = QStringLiteral("Invalid LUT grid step %1").arg(lutGridStep);

		return response;
	}

	const imtbase::IObjectCollection::DataPtr dataPtr = GetCalibrationData(calibrationId, errorMessage);
	if (!dataPtr.IsValid()){
		return response;
	}

	const i2d::ICalibration2d* calibrationPtr = dynamic_cast<const i2d::ICalibration2d*>(dataPtr.GetPtr());
	if (!imt2d::CCalibrationConverters::ToSdlCalibration(calibrationId, calibrationPtr, response, lutGridStep)){
		errorMessage = QStringLiteral("The type of the calibration '%1' is not supported").arg(QString::fromUtf8(calibrationId));
	}

	return response;
}


sdl::V1_0::imt2d::CTransformedPositions CCalibrationControllerComp::OnTransformPositions(
			const sdl::V1_0::imt2d::CTransformPositionsGqlRequest& transformPositionsRequest,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& errorMessage) const
{
	sdl::V1_0::imt2d::CTransformedPositions response;

	const sdl::V1_0::imt2d::TransformPositionsRequestArguments arguments = transformPositionsRequest.GetRequestedArguments();
	if (!arguments.input || !arguments.input->calibrationId || !arguments.input->direction){
		errorMessage = QStringLiteral("Calibration ID or direction is missing");

		return response;
	}

	const int positionsCount = arguments.input->positions ? int(arguments.input->positions->size()) : 0;
	if (!CheckPositionsCount(positionsCount, errorMessage)){
		return response;
	}

	const QByteArray calibrationId = *arguments.input->calibrationId;
	const imtbase::IObjectCollection::DataPtr dataPtr = GetCalibrationData(calibrationId, errorMessage);
	if (!dataPtr.IsValid()){
		return response;
	}

	const i2d::ICalibration2d& calibration = dynamic_cast<const i2d::ICalibration2d&>(*dataPtr.GetPtr());
	const imt2d::CCalibrationMeasurements::Direction direction = GetDirection(*arguments.input->direction);

	response.calibrationId = calibrationId;
	response.direction = *arguments.input->direction;

	imtsdl::TElementList<sdl::V1_0::imt2d::CTransformedPosition>& positions = response.positions.emplace();
	for (int i = 0; i < positionsCount; ++i){
		const istd::TNullableValue<sdl::V1_0::imt2d::CPoint2d>& sdlPosition = (*arguments.input->positions)[i];

		// The position stays missing where the calibration is not defined
		sdl::V1_0::imt2d::CTransformedPosition sdlResult;

		i2d::CVector2d position;
		i2d::CVector2d result;
		if (		sdlPosition &&
					imt2d::CGeometryConverters::FromSdlPoint(*sdlPosition, position) &&
					imt2d::CCalibrationMeasurements::TransformPosition(calibration, direction, position, result)){
			imt2d::CGeometryConverters::ToSdlPoint(result, sdlResult.position.emplace());
		}

		positions.append(sdlResult);
	}

	if (const imath::IUnitInfo* unitInfoPtr = imt2d::CCalibrationMeasurements::GetResultUnitInfo(calibration, direction)){
		imt2d::CCalibrationConverters::ToSdlUnitInfo(*unitInfoPtr, response.unit.emplace());
	}

	return response;
}


sdl::V1_0::imt2d::CMeasuredDistances CCalibrationControllerComp::OnMeasureDistances(
			const sdl::V1_0::imt2d::CMeasureDistancesGqlRequest& measureDistancesRequest,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& errorMessage) const
{
	sdl::V1_0::imt2d::CMeasuredDistances response;

	const sdl::V1_0::imt2d::MeasureDistancesRequestArguments arguments = measureDistancesRequest.GetRequestedArguments();
	if (!arguments.input || !arguments.input->calibrationId || !arguments.input->direction){
		errorMessage = QStringLiteral("Calibration ID or direction is missing");

		return response;
	}

	const int linesCount = arguments.input->lines ? int(arguments.input->lines->size()) : 0;
	if (!CheckPositionsCount(linesCount, errorMessage)){
		return response;
	}

	const QByteArray calibrationId = *arguments.input->calibrationId;
	const imtbase::IObjectCollection::DataPtr dataPtr = GetCalibrationData(calibrationId, errorMessage);
	if (!dataPtr.IsValid()){
		return response;
	}

	const i2d::ICalibration2d& calibration = dynamic_cast<const i2d::ICalibration2d&>(*dataPtr.GetPtr());
	const imt2d::CCalibrationMeasurements::Direction direction = GetDirection(*arguments.input->direction);

	response.calibrationId = calibrationId;
	response.direction = *arguments.input->direction;

	imtsdl::TElementList<sdl::V1_0::imt2d::CMeasuredDistance>& distances = response.distances.emplace();
	for (int i = 0; i < linesCount; ++i){
		const istd::TNullableValue<sdl::V1_0::imt2d::CLine2d>& sdlLine = (*arguments.input->lines)[i];

		// The distance stays missing where the calibration is not defined
		sdl::V1_0::imt2d::CMeasuredDistance sdlResult;
		sdlResult.isMeasured = false;

		i2d::CVector2d position1;
		i2d::CVector2d position2;
		double distance = 0.0;
		if (		sdlLine && sdlLine->point1 && sdlLine->point2 &&
					imt2d::CGeometryConverters::FromSdlPoint(*sdlLine->point1, position1) &&
					imt2d::CGeometryConverters::FromSdlPoint(*sdlLine->point2, position2) &&
					imt2d::CCalibrationMeasurements::MeasureDistance(calibration, direction, position1, position2, distance)){
			sdlResult.isMeasured = true;
			sdlResult.distance = distance;
		}

		distances.append(sdlResult);
	}

	if (const imath::IUnitInfo* unitInfoPtr = imt2d::CCalibrationMeasurements::GetResultUnitInfo(calibration, direction)){
		imt2d::CCalibrationConverters::ToSdlUnitInfo(*unitInfoPtr, response.unit.emplace());
	}

	return response;
}


imtbase::IObjectCollection::DataPtr CCalibrationControllerComp::GetCalibrationData(const QByteArray& calibrationId, QString& errorMessage) const
{
	if (!m_calibrationCollectionCompPtr.IsValid()){
		errorMessage = QStringLiteral("Calibration collection is not set");
		SendErrorMessage(0, errorMessage, "CCalibrationControllerComp");

		return imtbase::IObjectCollection::DataPtr();
	}

	QMutexLocker locker(&m_calibrationsMutex);

	if (m_loadedCalibrations.contains(calibrationId)){
		m_calibrationsOrder.removeOne(calibrationId);
		m_calibrationsOrder.append(calibrationId);

		return m_loadedCalibrations.value(calibrationId);
	}

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!m_calibrationCollectionCompPtr->GetObjectData(calibrationId, dataPtr) || !dataPtr.IsValid()){
		errorMessage = QStringLiteral("Calibration '%1' does not exist").arg(QString::fromUtf8(calibrationId));

		return imtbase::IObjectCollection::DataPtr();
	}

	if (dynamic_cast<const i2d::ICalibration2d*>(dataPtr.GetPtr()) == nullptr){
		errorMessage = QStringLiteral("Object '%1' is not a calibration").arg(QString::fromUtf8(calibrationId));

		return imtbase::IObjectCollection::DataPtr();
	}

	m_loadedCalibrations.insert(calibrationId, dataPtr);
	m_calibrationsOrder.append(calibrationId);

	const int maxCachedCalibrations = std::max(1, m_maxCachedCalibrationsAttrPtr.IsValid() ? *m_maxCachedCalibrationsAttrPtr : DefaultMaxCachedCalibrations);
	while (m_calibrationsOrder.size() > maxCachedCalibrations){
		m_loadedCalibrations.remove(m_calibrationsOrder.takeFirst());
	}

	return dataPtr;
}


bool CCalibrationControllerComp::CheckPositionsCount(int count, QString& errorMessage) const
{
	const int maxPositionsPerRequest = m_maxPositionsPerRequestAttrPtr.IsValid() ? *m_maxPositionsPerRequestAttrPtr : DefaultMaxPositionsPerRequest;
	if (count > maxPositionsPerRequest){
		errorMessage = QStringLiteral("Too many positions in one request: %1, at most %2").arg(count).arg(maxPositionsPerRequest);

		return false;
	}

	return true;
}


imt2d::CCalibrationMeasurements::Direction CCalibrationControllerComp::GetDirection(sdl::V1_0::imt2d::CalibrationDirection direction)
{
	return (direction == sdl::V1_0::imt2d::CalibrationDirection::VIEW_TO_LOGICAL) ?
				imt2d::CCalibrationMeasurements::D_VIEW_TO_LOGICAL :
				imt2d::CCalibrationMeasurements::D_LOGICAL_TO_VIEW;
}


} // namespace imt2dgql


