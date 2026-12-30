// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

// ACF includes
#include <istd/TInterfacePtr.h>
#include <i2d/CAffine2d.h>
#include <i2d/ICalibration2d.h>
#include <imath/CGeneralUnitInfo.h>

// ACF-Solutions includes
#include <icalib/CLUTCalibration2d.h>

// Generated includes
#include <GeneratedFiles/imt2dsdl/SDL/1.0/CPP/Calibration.h>


namespace imt2d
{

/**
	Conversion between the calibrations of AcfSln icalib (i2d::ICalibration2d) and the SDL types of Calibration.sdl.
	As in ACF, GetPositionAt maps logical coordinates (e.g. mm) to view positions (pixels).

	Supported models: icalib::CAffineCalibration2d (any i2d::CAffineTransformation2d), icalib::CPerspectiveCalibration2d,
	icalib::CSimpleLensCorrection, icalib::CLUTCalibration2d (only to SDL, as a grid of every step-th pixel) and
	icalib::CNoneCalibration2d (an empty chain).
	icalib holds the areas and unit infos of a calibration as pointers: the Create* functions do not set them,
	the caller converts them with FromSdlUnitInfo and CGeometryConverters::FromSdlRectangle and keeps them.
*/
class CCalibrationConverters
{
public:
	static constexpr int DefaultLutGridStep = 32;

	CCalibrationConverters() = delete;

	/**
		i2d::CAffine2d as Transform2d (QTransform layout: x' = m11 x + m21 y + m31, y' = m12 x + m22 y + m32).
	*/
	static void ToSdlAffine(const i2d::CAffine2d& affine, sdl::V1_0::imt2d::CTransform2d& sdlTransform);
	static bool FromSdlAffine(const sdl::V1_0::imt2d::CTransform2d& sdlTransform, i2d::CAffine2d& affine);

	static void ToSdlUnitInfo(const imath::IUnitInfo& unitInfo, sdl::V1_0::imt2d::CUnitInfo& sdlUnitInfo);
	static bool FromSdlUnitInfo(const sdl::V1_0::imt2d::CUnitInfo& sdlUnitInfo, imath::CGeneralUnitInfo& unitInfo);

	/**
		The LUT reduced to the nodes at every step-th pixel; NaN values of the LUT are null.
	*/
	static bool ToSdlLutGrid(const icalib::CLUTCalibration2d& calibration, int step, sdl::V1_0::imt2d::CLutCalibrationGrid& sdlGrid);

	/**
		The model of a single calibration; false for an unknown calibration and for icalib::CNoneCalibration2d.
	*/
	static bool ToSdlModel(
				const i2d::ICalibration2d& calibration,
				sdl::V1_0::imt2d::CalibrationModel& sdlModel,
				int lutGridStep = DefaultLutGridStep);

	/**
		The calibration with its areas and units. A missing calibration and icalib::CNoneCalibration2d give an empty chain.
		\return	false for an unknown calibration type.
	*/
	static bool ToSdlCalibration(
				const QByteArray& id,
				const i2d::ICalibration2d* calibrationPtr,
				sdl::V1_0::imt2d::CCalibration2d& sdlCalibration,
				int lutGridStep = DefaultLutGridStep);

	/**
		The icalib calibration of the model; null for a LUT grid (it is for the display only) and for missing fields.
	*/
	static istd::TUniqueInterfacePtr<i2d::ICalibration2d> CreateCalibration(const sdl::V1_0::imt2d::CalibrationModel& sdlModel);

	/**
		The icalib calibration of the chain: icalib::CNoneCalibration2d for an empty chain, the model for one model,
		one icalib::CAffineCalibration2d for a chain of affine models; null otherwise.
	*/
	static istd::TUniqueInterfacePtr<i2d::ICalibration2d> CreateCalibration(const sdl::V1_0::imt2d::CCalibration2d& sdlCalibration);
};


} // namespace imt2d


