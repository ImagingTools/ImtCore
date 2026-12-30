// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <i2d/CVector2d.h>
#include <i2d/ICalibration2d.h>
#include <imath/IUnitInfo.h>


namespace imt2d
{


/**
	Exact positions and distances with the original calibration (i2d::ITransformation2d::EM_EXACT), for the
	server side of the measurements (Sdl/imt2d/1.0/CalibrationMeasurement.sdl). The client calculates for the
	display only; a LUT calibration is there a sampled grid.
*/
class CCalibrationMeasurements
{
public:
	enum Direction
	{
		/**
			Logical coordinates (e.g. mm) to view coordinates (pixels): i2d::ICalibration2d::GetPositionAt.
		*/
		D_LOGICAL_TO_VIEW,

		/**
			View coordinates to logical coordinates: i2d::ICalibration2d::GetInvPositionAt.
		*/
		D_VIEW_TO_LOGICAL
	};

	CCalibrationMeasurements() = delete;

	/**
		The position in the other coordinate system.
		\return	false where the calibration is not defined.
	*/
	static bool TransformPosition(
				const i2d::ICalibration2d& calibration,
				Direction direction,
				const i2d::CVector2d& position,
				i2d::CVector2d& result);

	/**
		The distance of two positions after the transformation: D_LOGICAL_TO_VIEW the distance in the view
		(i2d::ITransformation2d::GetDistance, or of the transformed positions where it is not defined, e.g. for a LUT),
		D_VIEW_TO_LOGICAL the distance in logical units.
		\return	false where the calibration is not defined.
	*/
	static bool MeasureDistance(
				const i2d::ICalibration2d& calibration,
				Direction direction,
				const i2d::CVector2d& position1,
				const i2d::CVector2d& position2,
				double& distance);

	/**
		The unit of the results: the argument unit for D_VIEW_TO_LOGICAL, the result unit for D_LOGICAL_TO_VIEW;
		null if the calibration has none.
	*/
	static const imath::IUnitInfo* GetResultUnitInfo(const i2d::ICalibration2d& calibration, Direction direction);
};


} // namespace imt2d


