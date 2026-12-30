// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imt2d/CCalibrationMeasurements.h>


// STL includes
#include <cmath>


namespace imt2d
{


// public static methods

bool CCalibrationMeasurements::TransformPosition(
			const i2d::ICalibration2d& calibration,
			Direction direction,
			const i2d::CVector2d& position,
			i2d::CVector2d& result)
{
	const bool isTransformed = (direction == D_LOGICAL_TO_VIEW) ?
				calibration.GetPositionAt(position, result, i2d::ITransformation2d::EM_EXACT) :
				calibration.GetInvPositionAt(position, result, i2d::ITransformation2d::EM_EXACT);

	return isTransformed && std::isfinite(result.GetX()) && std::isfinite(result.GetY());
}


bool CCalibrationMeasurements::MeasureDistance(
			const i2d::ICalibration2d& calibration,
			Direction direction,
			const i2d::CVector2d& position1,
			const i2d::CVector2d& position2,
			double& distance)
{
	if (direction == D_LOGICAL_TO_VIEW){
		double viewDistance = 0.0;
		if (calibration.GetDistance(position1, position2, viewDistance, i2d::ITransformation2d::EM_EXACT) && std::isfinite(viewDistance)){
			distance = viewDistance;

			return true;
		}
	}

	i2d::CVector2d result1;
	i2d::CVector2d result2;
	if (!TransformPosition(calibration, direction, position1, result1) || !TransformPosition(calibration, direction, position2, result2)){
		return false;
	}

	distance = result1.GetDistance(result2);

	return true;
}


const imath::IUnitInfo* CCalibrationMeasurements::GetResultUnitInfo(const i2d::ICalibration2d& calibration, Direction direction)
{
	return (direction == D_VIEW_TO_LOGICAL) ? calibration.GetArgumentUnitInfo() : calibration.GetResultUnitInfo();
}


} // namespace imt2d


