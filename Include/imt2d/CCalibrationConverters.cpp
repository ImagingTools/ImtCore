// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imt2d/CCalibrationConverters.h>


// STL includes
#include <cmath>

// ACF includes
#include <i2d/CAffineTransformation2d.h>
#include <i2d/CMatrix2d.h>

// ACF-Solutions includes
#include <icalib/CAffineCalibration2d.h>
#include <icalib/CNoneCalibration2d.h>
#include <icalib/CPerspectiveCalibration2d.h>
#include <icalib/CSimpleLensCorrection.h>

// ImtCore includes
#include <imt2d/CGeometryConverters.h>


namespace imt2d
{


// public static methods

void CCalibrationConverters::ToSdlAffine(const i2d::CAffine2d& affine, sdl::V1_0::imt2d::CTransform2d& sdlTransform)
{
	const i2d::CMatrix2d& deform = affine.GetDeformMatrix();
	const i2d::CVector2d& translation = affine.GetTranslation();

	sdlTransform.m11 = deform.GetAt(0, 0);
	sdlTransform.m12 = deform.GetAt(0, 1);
	sdlTransform.m13 = 0.0;
	sdlTransform.m21 = deform.GetAt(1, 0);
	sdlTransform.m22 = deform.GetAt(1, 1);
	sdlTransform.m23 = 0.0;
	sdlTransform.m31 = translation.GetX();
	sdlTransform.m32 = translation.GetY();
	sdlTransform.m33 = 1.0;
}


bool CCalibrationConverters::FromSdlAffine(const sdl::V1_0::imt2d::CTransform2d& sdlTransform, i2d::CAffine2d& affine)
{
	if (		!sdlTransform.m11 || !sdlTransform.m12 ||
				!sdlTransform.m21 || !sdlTransform.m22 ||
				!sdlTransform.m31 || !sdlTransform.m32){
		return false;
	}

	affine = i2d::CAffine2d(
				i2d::CMatrix2d(*sdlTransform.m11, *sdlTransform.m12, *sdlTransform.m21, *sdlTransform.m22),
				i2d::CVector2d(*sdlTransform.m31, *sdlTransform.m32));

	return true;
}


void CCalibrationConverters::ToSdlUnitInfo(const imath::IUnitInfo& unitInfo, sdl::V1_0::imt2d::CUnitInfo& sdlUnitInfo)
{
	sdlUnitInfo.unitName = unitInfo.GetUnitName();
	sdlUnitInfo.displayMultiplicationFactor = unitInfo.GetDisplayMultiplicationFactor();
}


bool CCalibrationConverters::FromSdlUnitInfo(const sdl::V1_0::imt2d::CUnitInfo& sdlUnitInfo, imath::CGeneralUnitInfo& unitInfo)
{
	if (!sdlUnitInfo.unitName){
		return false;
	}

	unitInfo.SetUnitName(*sdlUnitInfo.unitName);
	unitInfo.SetDisplayMultiplicationFactor(sdlUnitInfo.displayMultiplicationFactor.value_or(1.0));

	return true;
}


bool CCalibrationConverters::ToSdlLutGrid(
			const icalib::CLUTCalibration2d& calibration,
			int step,
			sdl::V1_0::imt2d::CLutCalibrationGrid& sdlGrid)
{
	const iimg::CGeneralBitmap& lut = calibration.GetLut();
	const istd::CIndex2d lutSize = lut.GetImageSize();
	if (step <= 0 || lut.GetPixelFormat() != iimg::IBitmap::PF_XY32 || lutSize.GetX() <= 0 || lutSize.GetY() <= 0){
		return false;
	}

	const int columns = (lutSize.GetX() - 1) / step + 1;
	const int rows = (lutSize.GetY() - 1) / step + 1;

	sdl::V1_0::imt2d::CPoint2d& sdlImageSize = sdlGrid.imageSize.emplace();
	sdlImageSize.x = double(lutSize.GetX());
	sdlImageSize.y = double(lutSize.GetY());
	sdlGrid.step = step;
	sdlGrid.columns = columns;
	sdlGrid.rows = rows;

	imtsdl::TElementList<double>& values = sdlGrid.values.emplace();
	values.clear();
	values.reserve(columns * rows * 2);

	for (int row = 0; row < rows; ++row){
		const float* linePtr = static_cast<const float*>(lut.GetLinePtr(row * step));
		for (int column = 0; column < columns; ++column){
			const float x = linePtr[2 * column * step];
			const float y = linePtr[2 * column * step + 1];
			if (std::isnan(x) || std::isnan(y)){
				values.append(istd::TNullableValue<double>());
				values.append(istd::TNullableValue<double>());
			}
			else{
				values.append(double(x));
				values.append(double(y));
			}
		}
	}

	return true;
}


bool CCalibrationConverters::ToSdlModel(
			const i2d::ICalibration2d& calibration,
			sdl::V1_0::imt2d::CalibrationModel& sdlModel,
			int lutGridStep)
{
	if (const auto* affinePtr = dynamic_cast<const i2d::CAffineTransformation2d*>(&calibration)){
		sdl::V1_0::imt2d::CAffineCalibration2d sdlAffine;
		ToSdlAffine(affinePtr->GetTransformation(), sdlAffine.transform.emplace());
		sdlModel = sdlAffine;

		return true;
	}

	if (const auto* perspectivePtr = dynamic_cast<const icalib::CPerspectiveCalibration2d*>(&calibration)){
		sdl::V1_0::imt2d::CPerspectiveCalibration2d sdlPerspective;
		ToSdlAffine(perspectivePtr->GetAffinePart(), sdlPerspective.affinePart.emplace());
		CGeometryConverters::ToSdlPoint(perspectivePtr->GetPerspAxis(), sdlPerspective.perspectiveAxis.emplace());
		sdlModel = sdlPerspective;

		return true;
	}

	if (const auto* lensPtr = dynamic_cast<const icalib::CSimpleLensCorrection*>(&calibration)){
		sdl::V1_0::imt2d::CSimpleLensCorrection sdlLens;
		CGeometryConverters::ToSdlPoint(lensPtr->GetOpticalCenter(), sdlLens.opticalCenter.emplace());
		sdlLens.distortionFactor = lensPtr->GetDistortionFactor();
		sdlLens.scaleFactor = lensPtr->GetScaleFactor();
		sdlModel = sdlLens;

		return true;
	}

	if (const auto* lutPtr = dynamic_cast<const icalib::CLUTCalibration2d*>(&calibration)){
		sdl::V1_0::imt2d::CLutCalibrationGrid sdlGrid;
		if (!ToSdlLutGrid(*lutPtr, lutGridStep, sdlGrid)){
			return false;
		}

		sdlModel = sdlGrid;

		return true;
	}

	return false;
}


bool CCalibrationConverters::ToSdlCalibration(
			const QByteArray& id,
			const i2d::ICalibration2d* calibrationPtr,
			sdl::V1_0::imt2d::CCalibration2d& sdlCalibration,
			int lutGridStep)
{
	sdlCalibration.id = id;
	imtsdl::TElementList<sdl::V1_0::imt2d::CalibrationModel>& chain = sdlCalibration.chain.emplace();
	chain.clear();

	if (calibrationPtr == nullptr){
		return true;
	}

	if (dynamic_cast<const icalib::CNoneCalibration2d*>(calibrationPtr) == nullptr){
		sdl::V1_0::imt2d::CalibrationModel sdlModel;
		if (!ToSdlModel(*calibrationPtr, sdlModel, lutGridStep)){
			return false;
		}

		chain.append(sdlModel);
	}

	if (const i2d::CRectangle* areaPtr = calibrationPtr->GetArgumentArea()){
		CGeometryConverters::ToSdlRectangle(*areaPtr, sdlCalibration.argumentArea.emplace());
	}

	if (const i2d::CRectangle* areaPtr = calibrationPtr->GetResultArea()){
		CGeometryConverters::ToSdlRectangle(*areaPtr, sdlCalibration.resultArea.emplace());
	}

	if (const imath::IUnitInfo* unitInfoPtr = calibrationPtr->GetArgumentUnitInfo()){
		ToSdlUnitInfo(*unitInfoPtr, sdlCalibration.argumentUnit.emplace());
	}

	if (const imath::IUnitInfo* unitInfoPtr = calibrationPtr->GetResultUnitInfo()){
		ToSdlUnitInfo(*unitInfoPtr, sdlCalibration.resultUnit.emplace());
	}

	return true;
}


istd::TUniqueInterfacePtr<i2d::ICalibration2d> CCalibrationConverters::CreateCalibration(const sdl::V1_0::imt2d::CalibrationModel& sdlModel)
{
	if (const auto* sdlAffinePtr = std::get_if<sdl::V1_0::imt2d::CAffineCalibration2d>(&sdlModel)){
		i2d::CAffine2d affine;
		if (!sdlAffinePtr->transform || !FromSdlAffine(*sdlAffinePtr->transform, affine)){
			return nullptr;
		}

		return new icalib::CAffineCalibration2d(affine);
	}

	if (const auto* sdlPerspectivePtr = std::get_if<sdl::V1_0::imt2d::CPerspectiveCalibration2d>(&sdlModel)){
		i2d::CAffine2d affinePart;
		i2d::CVector2d perspectiveAxis;
		if (		!sdlPerspectivePtr->affinePart ||
					!sdlPerspectivePtr->perspectiveAxis ||
					!FromSdlAffine(*sdlPerspectivePtr->affinePart, affinePart) ||
					!CGeometryConverters::FromSdlPoint(*sdlPerspectivePtr->perspectiveAxis, perspectiveAxis)){
			return nullptr;
		}

		return new icalib::CPerspectiveCalibration2d(affinePart, perspectiveAxis);
	}

	if (const auto* sdlLensPtr = std::get_if<sdl::V1_0::imt2d::CSimpleLensCorrection>(&sdlModel)){
		i2d::CVector2d opticalCenter;
		if (		!sdlLensPtr->opticalCenter ||
					!sdlLensPtr->distortionFactor ||
					!sdlLensPtr->scaleFactor ||
					!CGeometryConverters::FromSdlPoint(*sdlLensPtr->opticalCenter, opticalCenter)){
			return nullptr;
		}

		return new icalib::CSimpleLensCorrection(opticalCenter, *sdlLensPtr->distortionFactor, *sdlLensPtr->scaleFactor);
	}

	return nullptr;
}


istd::TUniqueInterfacePtr<i2d::ICalibration2d> CCalibrationConverters::CreateCalibration(const sdl::V1_0::imt2d::CCalibration2d& sdlCalibration)
{
	const int modelsCount = sdlCalibration.chain ? int(sdlCalibration.chain->size()) : 0;
	if (modelsCount == 0){
		return new icalib::CNoneCalibration2d();
	}

	const imtsdl::TElementList<sdl::V1_0::imt2d::CalibrationModel>& chain = *sdlCalibration.chain;
	if (modelsCount == 1){
		return chain[0] ? CreateCalibration(*chain[0]) : nullptr;
	}

	// Affine models applied one after the other: the product, the last model on the left
	i2d::CAffine2d combined;
	combined.Reset();
	for (int modelIndex = 0; modelIndex < modelsCount; ++modelIndex){
		if (!chain[modelIndex]){
			return nullptr;
		}

		const auto* sdlAffinePtr = std::get_if<sdl::V1_0::imt2d::CAffineCalibration2d>(&*chain[modelIndex]);
		i2d::CAffine2d affine;
		if (sdlAffinePtr == nullptr || !sdlAffinePtr->transform || !FromSdlAffine(*sdlAffinePtr->transform, affine)){
			return nullptr;
		}

		combined = affine.GetApply(combined);
	}

	return new icalib::CAffineCalibration2d(combined);
}


} // namespace imt2d


