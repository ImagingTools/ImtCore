// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CCalibrationMeasurementsTest.h"


// STL includes
#include <cmath>

// Qt includes
#include <QtTest/QtTest>

// ACF includes
#include <itest/CStandardTestExecutor.h>
#include <iimg/CGeneralBitmap.h>
#include <imath/CGeneralUnitInfo.h>

// ACF-Solutions includes
#include <icalib/CAffineCalibration2d.h>
#include <icalib/CLUTCalibration2d.h>

// ImtCore includes
#include <imt2d/CCalibrationMeasurements.h>


namespace
{


// The affine reference calibration of CCalibrationConvertersTest and tst_GraphicsCalibration2d.qml
const i2d::CAffine2d s_affine(i2d::CMatrix2d(2.0, 0.5, -0.25, 1.5), i2d::CVector2d(10.0, -5.0));


bool IsNear(double value, double expected, double tolerance = 1e-9)
{
	return std::fabs(value - expected) <= tolerance * std::max(1.0, std::fabs(expected));
}


bool IsNear(const i2d::CVector2d& value, const i2d::CVector2d& expected, double tolerance = 1e-9)
{
	return IsNear(value.GetX(), expected.GetX(), tolerance) && IsNear(value.GetY(), expected.GetY(), tolerance);
}


// 10 x 7 pixels, the logical position of pixel (x, y) is (0.5 x + 1, 0.25 y - 2)
void CreateLinearLut(icalib::CLUTCalibration2d& calibration)
{
	iimg::CGeneralBitmap lut;
	QVERIFY(lut.CreateBitmap(iimg::IBitmap::PF_XY32, istd::CIndex2d(10, 7)));
	for (int y = 0; y < 7; ++y){
		float* linePtr = static_cast<float*>(lut.GetLinePtr(y));
		for (int x = 0; x < 10; ++x){
			linePtr[2 * x] = float(0.5 * x + 1.0);
			linePtr[2 * x + 1] = float(0.25 * y - 2.0);
		}
	}

	calibration.SetLut(lut);
}


} // namespace


void CCalibrationMeasurementsTest::testAffinePositions()
{
	icalib::CAffineCalibration2d calibration(s_affine);

	i2d::CVector2d result;
	QVERIFY(imt2d::CCalibrationMeasurements::TransformPosition(
				calibration, imt2d::CCalibrationMeasurements::D_LOGICAL_TO_VIEW, i2d::CVector2d(10.0, 5.0), result));
	QVERIFY(IsNear(result, i2d::CVector2d(28.75, 7.5)));

	QVERIFY(imt2d::CCalibrationMeasurements::TransformPosition(
				calibration, imt2d::CCalibrationMeasurements::D_VIEW_TO_LOGICAL, i2d::CVector2d(400.0, 300.0), result));
	QVERIFY(IsNear(result, i2d::CVector2d(211.6, 132.8)));
}


void CCalibrationMeasurementsTest::testAffineDistances()
{
	icalib::CAffineCalibration2d calibration(s_affine);

	// In the view: i2d::ITransformation2d::GetDistance
	double distance = 0.0;
	QVERIFY(imt2d::CCalibrationMeasurements::MeasureDistance(
				calibration, imt2d::CCalibrationMeasurements::D_LOGICAL_TO_VIEW,
				i2d::CVector2d(10.0, 5.0), i2d::CVector2d(-20.0, 30.0), distance));
	QVERIFY2(IsNear(distance, 69.96650984578265), QByteArray::number(distance, 'g', 17).constData());

	// In logical units: (211.6, 132.8) to (51.28, -43.76)
	QVERIFY(imt2d::CCalibrationMeasurements::MeasureDistance(
				calibration, imt2d::CCalibrationMeasurements::D_VIEW_TO_LOGICAL,
				i2d::CVector2d(400.0, 300.0), i2d::CVector2d(123.5, -45.0), distance));
	const double expected = std::sqrt(160.32 * 160.32 + 176.56 * 176.56);
	QVERIFY2(IsNear(distance, expected), QByteArray::number(distance, 'g', 17).constData());
}


void CCalibrationMeasurementsTest::testLutMeasurements()
{
	icalib::CLUTCalibration2d calibration;
	CreateLinearLut(calibration);

	// Pixel to logical: the bilinear interpolation of the LUT
	i2d::CVector2d result;
	QVERIFY(imt2d::CCalibrationMeasurements::TransformPosition(
				calibration, imt2d::CCalibrationMeasurements::D_VIEW_TO_LOGICAL, i2d::CVector2d(2.5, 2.0), result));
	QVERIFY(IsNear(result, i2d::CVector2d(2.25, -1.5)));

	double distance = 0.0;
	QVERIFY(imt2d::CCalibrationMeasurements::MeasureDistance(
				calibration, imt2d::CCalibrationMeasurements::D_VIEW_TO_LOGICAL,
				i2d::CVector2d(2.0, 2.0), i2d::CVector2d(6.0, 4.0), distance));
	QVERIFY2(IsNear(distance, std::sqrt(4.25)), QByteArray::number(distance, 'g', 17).constData());

	// Logical to pixel: CLUTCalibration2d::GetDistance is not defined, the distance of the positions is measured
	QVERIFY(imt2d::CCalibrationMeasurements::MeasureDistance(
				calibration, imt2d::CCalibrationMeasurements::D_LOGICAL_TO_VIEW,
				i2d::CVector2d(2.0, -1.5), i2d::CVector2d(4.0, -1.0), distance));
	QVERIFY2(IsNear(distance, std::sqrt(20.0), 1e-6), QByteArray::number(distance, 'g', 17).constData());

	// Outside of the LUT
	QVERIFY(!imt2d::CCalibrationMeasurements::TransformPosition(
				calibration, imt2d::CCalibrationMeasurements::D_VIEW_TO_LOGICAL, i2d::CVector2d(20.0, 2.0), result));
	QVERIFY(!imt2d::CCalibrationMeasurements::MeasureDistance(
				calibration, imt2d::CCalibrationMeasurements::D_VIEW_TO_LOGICAL,
				i2d::CVector2d(2.0, 2.0), i2d::CVector2d(20.0, 2.0), distance));
}


void CCalibrationMeasurementsTest::testResultUnit()
{
	const imath::CGeneralUnitInfo argumentUnit(imath::IUnitInfo::UT_UNKNOWN, "mm", 1.0);
	const imath::CGeneralUnitInfo resultUnit(imath::IUnitInfo::UT_UNKNOWN, "px", 1.0);

	icalib::CAffineCalibration2d calibration(s_affine);
	QVERIFY(imt2d::CCalibrationMeasurements::GetResultUnitInfo(calibration, imt2d::CCalibrationMeasurements::D_VIEW_TO_LOGICAL) == nullptr);

	calibration.SetArgumentUnitInfo(&argumentUnit);
	calibration.SetResultUnitInfo(&resultUnit);
	QCOMPARE(imt2d::CCalibrationMeasurements::GetResultUnitInfo(
				calibration, imt2d::CCalibrationMeasurements::D_VIEW_TO_LOGICAL)->GetUnitName(), QStringLiteral("mm"));
	QCOMPARE(imt2d::CCalibrationMeasurements::GetResultUnitInfo(
				calibration, imt2d::CCalibrationMeasurements::D_LOGICAL_TO_VIEW)->GetUnitName(), QStringLiteral("px"));
}


I_ADD_TEST(CCalibrationMeasurementsTest);


