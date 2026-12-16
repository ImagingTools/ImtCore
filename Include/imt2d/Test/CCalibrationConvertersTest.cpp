// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CCalibrationConvertersTest.h"


// STL includes
#include <cmath>
#include <limits>

// Qt includes
#include <QtTest/QtTest>

// ACF includes
#include <itest/CStandardTestExecutor.h>
#include <iimg/CGeneralBitmap.h>

// ACF-Solutions includes
#include <icalib/CAffineCalibration2d.h>
#include <icalib/CLUTCalibration2d.h>
#include <icalib/CNoneCalibration2d.h>
#include <icalib/CPerspectiveCalibration2d.h>
#include <icalib/CSimpleLensCorrection.h>

// ImtCore includes
#include <imt2d/imt2d.h>
#include <imt2d/CCalibrationConverters.h>


namespace
{


// The reference calibrations (the same in tst_GraphicsCalibration2d.qml)
const i2d::CAffine2d s_affine(i2d::CMatrix2d(2.0, 0.5, -0.25, 1.5), i2d::CVector2d(10.0, -5.0));
const i2d::CAffine2d s_perspectiveAffinePart(i2d::CMatrix2d(1.2, 0.1, -0.05, 0.9), i2d::CVector2d(100.0, 50.0));
const i2d::CVector2d s_perspectiveAxis(0.001, -0.0005);
const i2d::CVector2d s_opticalCenter(320.0, 240.0);
constexpr double s_distortionFactor	= 0.0004;
constexpr double s_scaleFactor		= 2.0;

const i2d::CVector2d s_logPositions[] = {
	i2d::CVector2d(0.0, 0.0),
	i2d::CVector2d(10.0, 5.0),
	i2d::CVector2d(-20.0, 30.0),
	i2d::CVector2d(55.5, -12.25)};

const i2d::CVector2d s_viewPositions[] = {
	i2d::CVector2d(400.0, 300.0),
	i2d::CVector2d(123.5, -45.0)};


struct ReferenceValues
{
	i2d::CVector2d positions[4];	// GetPositionAt(s_logPositions)
	i2d::CVector2d invPositions[2];	// GetInvPositionAt(s_viewPositions)
	double distance;				// GetDistance(s_logPositions[1], s_logPositions[2])
};


const ReferenceValues s_affineReference = {
	{i2d::CVector2d(10.0, -5.0), i2d::CVector2d(28.75, 7.5), i2d::CVector2d(-37.5, 30.0), i2d::CVector2d(124.0625, 4.375)},
	{i2d::CVector2d(211.6, 132.8), i2d::CVector2d(51.28, -43.76)},
	69.96650984578265};

const ReferenceValues s_perspectiveReference = {
	{i2d::CVector2d(100.0, 50.0), i2d::CVector2d(110.91811414392059, 55.086848635235725),
				i2d::CVector2d(77.20207253886011, 77.72020725388602), i2d::CVector2d(157.50618156128573, 41.940421523607675)},
	{i2d::CVector2d(318.9655172413793, 298.8505747126436), i2d::CVector2d(23.053265105920406, -112.07147970411219)},
	40.60837824728539};

const ReferenceValues s_lensReference = {
	{i2d::CVector2d(320.0, 240.0), i2d::CVector2d(340.0894427191, 250.04472135955),
				i2d::CVector2d(279.42311179592576, 300.8653323061113), i2d::CVector2d(433.52351121455797, 214.94300878597593)},
	{i2d::CVector2d(39.23048454132649, 29.422863405994867), i2d::CVector2d(-92.25275192032232, -133.80170125848275)},
	79.13999118436796};


bool IsNear(double value, double expected)
{
	return std::fabs(value - expected) <= 1e-9 * std::max(1.0, std::fabs(expected));
}


bool IsNear(const i2d::CVector2d& value, const i2d::CVector2d& expected)
{
	return IsNear(value.GetX(), expected.GetX()) && IsNear(value.GetY(), expected.GetY());
}


QByteArray ToText(const i2d::CVector2d& value)
{
	return QByteArray::number(value.GetX(), 'g', 17) + ", " + QByteArray::number(value.GetY(), 'g', 17);
}


void VerifyReference(const i2d::ICalibration2d& calibration, const ReferenceValues& reference)
{
	for (int i = 0; i < 4; ++i){
		i2d::CVector2d position;
		QVERIFY(calibration.GetPositionAt(s_logPositions[i], position));
		QVERIFY2(IsNear(position, reference.positions[i]), ToText(position).constData());
	}

	for (int i = 0; i < 2; ++i){
		i2d::CVector2d position;
		QVERIFY(calibration.GetInvPositionAt(s_viewPositions[i], position));
		QVERIFY2(IsNear(position, reference.invPositions[i]), ToText(position).constData());
	}

	double distance = 0.0;
	QVERIFY(calibration.GetDistance(s_logPositions[1], s_logPositions[2], distance));
	QVERIFY2(IsNear(distance, reference.distance), QByteArray::number(distance, 'g', 17).constData());
}


// The calibration converted to SDL and back gives the same reference values
void VerifySdlRoundTrip(const i2d::ICalibration2d& calibration, const ReferenceValues& reference)
{
	sdl::V1_0::imt2d::CCalibration2d sdlCalibration;
	QVERIFY(imt2d::CCalibrationConverters::ToSdlCalibration("calib", &calibration, sdlCalibration));
	QCOMPARE(*sdlCalibration.id, QByteArray("calib"));
	QCOMPARE(int(sdlCalibration.chain->size()), 1);

	istd::TUniqueInterfacePtr<i2d::ICalibration2d> createdPtr = imt2d::CCalibrationConverters::CreateCalibration(sdlCalibration);
	QVERIFY(createdPtr.IsValid());
	VerifyReference(*createdPtr, reference);
}


} // namespace


void CCalibrationConvertersTest::testAffineRoundTrip()
{
	sdl::V1_0::imt2d::CTransform2d sdlTransform;
	imt2d::CCalibrationConverters::ToSdlAffine(s_affine, sdlTransform);
	QCOMPARE(*sdlTransform.m11, 2.0);
	QCOMPARE(*sdlTransform.m12, 0.5);
	QCOMPARE(*sdlTransform.m21, -0.25);
	QCOMPARE(*sdlTransform.m22, 1.5);
	QCOMPARE(*sdlTransform.m31, 10.0);
	QCOMPARE(*sdlTransform.m32, -5.0);
	QCOMPARE(*sdlTransform.m33, 1.0);

	i2d::CAffine2d affine;
	QVERIFY(imt2d::CCalibrationConverters::FromSdlAffine(sdlTransform, affine));
	QVERIFY(IsNear(affine.GetApply(i2d::CVector2d(3.0, 4.0)), s_affine.GetApply(i2d::CVector2d(3.0, 4.0))));
}


void CCalibrationConvertersTest::testAffineReference()
{
	const icalib::CAffineCalibration2d calibration(s_affine);
	VerifyReference(calibration, s_affineReference);
	VerifySdlRoundTrip(calibration, s_affineReference);
}


void CCalibrationConvertersTest::testPerspectiveReference()
{
	const icalib::CPerspectiveCalibration2d calibration(s_perspectiveAffinePart, s_perspectiveAxis);
	VerifyReference(calibration, s_perspectiveReference);
	VerifySdlRoundTrip(calibration, s_perspectiveReference);
}


void CCalibrationConvertersTest::testLensReference()
{
	const icalib::CSimpleLensCorrection calibration(s_opticalCenter, s_distortionFactor, s_scaleFactor);
	VerifyReference(calibration, s_lensReference);
	VerifySdlRoundTrip(calibration, s_lensReference);
}


void CCalibrationConvertersTest::testAffineChain()
{
	// Scaling by 2, then moving by (1, 2): one affine calibration
	sdl::V1_0::imt2d::CCalibration2d sdlCalibration;
	sdlCalibration.id = QByteArray("chain");
	imtsdl::TElementList<sdl::V1_0::imt2d::CalibrationModel>& chain = sdlCalibration.chain.emplace();

	sdl::V1_0::imt2d::CAffineCalibration2d sdlScale;
	imt2d::CCalibrationConverters::ToSdlAffine(i2d::CAffine2d(i2d::CMatrix2d(2.0, 0.0, 0.0, 2.0)), sdlScale.transform.emplace());
	chain.append(sdl::V1_0::imt2d::CalibrationModel(sdlScale));

	sdl::V1_0::imt2d::CAffineCalibration2d sdlMove;
	imt2d::CCalibrationConverters::ToSdlAffine(i2d::CAffine2d(i2d::CMatrix2d(1.0, 0.0, 0.0, 1.0), i2d::CVector2d(1.0, 2.0)), sdlMove.transform.emplace());
	chain.append(sdl::V1_0::imt2d::CalibrationModel(sdlMove));

	istd::TUniqueInterfacePtr<i2d::ICalibration2d> calibrationPtr = imt2d::CCalibrationConverters::CreateCalibration(sdlCalibration);
	QVERIFY(calibrationPtr.IsValid());

	i2d::CVector2d position;
	QVERIFY(calibrationPtr->GetPositionAt(i2d::CVector2d(3.0, 4.0), position));
	QVERIFY2(IsNear(position, i2d::CVector2d(7.0, 10.0)), ToText(position).constData());

	// A lens correction in a chain has no icalib class
	sdl::V1_0::imt2d::CSimpleLensCorrection sdlLens;
	imt2d::CGeometryConverters::ToSdlPoint(s_opticalCenter, sdlLens.opticalCenter.emplace());
	sdlLens.distortionFactor = s_distortionFactor;
	sdlLens.scaleFactor = s_scaleFactor;
	chain.append(sdl::V1_0::imt2d::CalibrationModel(sdlLens));
	QVERIFY(!imt2d::CCalibrationConverters::CreateCalibration(sdlCalibration).IsValid());
}


void CCalibrationConvertersTest::testLutGrid()
{
	// 10 x 7 pixels, logical position (0.5 x + 1, 0.25 y - 2); pixel (3, 3) is not defined
	iimg::CGeneralBitmap lut;
	QVERIFY(lut.CreateBitmap(iimg::IBitmap::PF_XY32, istd::CIndex2d(10, 7)));
	for (int y = 0; y < 7; ++y){
		float* linePtr = static_cast<float*>(lut.GetLinePtr(y));
		for (int x = 0; x < 10; ++x){
			linePtr[2 * x] = float(0.5 * x + 1.0);
			linePtr[2 * x + 1] = float(0.25 * y - 2.0);
		}
	}

	static_cast<float*>(lut.GetLinePtr(3))[6] = std::numeric_limits<float>::quiet_NaN();

	icalib::CLUTCalibration2d calibration;
	calibration.SetLut(lut);

	sdl::V1_0::imt2d::CLutCalibrationGrid sdlGrid;
	QVERIFY(imt2d::CCalibrationConverters::ToSdlLutGrid(calibration, 3, sdlGrid));
	QCOMPARE(*sdlGrid.imageSize->x, 10.0);
	QCOMPARE(*sdlGrid.imageSize->y, 7.0);
	QCOMPARE(*sdlGrid.step, 3);
	QCOMPARE(*sdlGrid.columns, 4);
	QCOMPARE(*sdlGrid.rows, 3);
	QCOMPARE(int(sdlGrid.values->size()), 4 * 3 * 2);

	// Node (2, 1) is the pixel (6, 3)
	const int nodeIndex = (1 * 4 + 2) * 2;
	QCOMPARE(*(*sdlGrid.values)[nodeIndex], 4.0);
	QCOMPARE(*(*sdlGrid.values)[nodeIndex + 1], -1.25);

	// Node (1, 1) is the undefined pixel (3, 3)
	QVERIFY(!(*sdlGrid.values)[(1 * 4 + 1) * 2]);
	QVERIFY(!(*sdlGrid.values)[(1 * 4 + 1) * 2 + 1]);

	sdl::V1_0::imt2d::CalibrationModel sdlModel;
	QVERIFY(imt2d::CCalibrationConverters::ToSdlModel(calibration, sdlModel, 3));
	QVERIFY(std::get_if<sdl::V1_0::imt2d::CLutCalibrationGrid>(&sdlModel) != nullptr);

	// The grid is for the display only
	QVERIFY(!imt2d::CCalibrationConverters::CreateCalibration(sdlModel).IsValid());

	QVERIFY(!imt2d::CCalibrationConverters::ToSdlLutGrid(calibration, 0, sdlGrid));
}


void CCalibrationConvertersTest::testNoneCalibration()
{
	sdl::V1_0::imt2d::CCalibration2d sdlCalibration;
	QVERIFY(imt2d::CCalibrationConverters::ToSdlCalibration("none", nullptr, sdlCalibration));
	QVERIFY(sdlCalibration.chain->isEmpty());

	icalib::CNoneCalibration2d noneCalibration;
	QVERIFY(imt2d::CCalibrationConverters::ToSdlCalibration("none", &noneCalibration, sdlCalibration));
	QVERIFY(sdlCalibration.chain->isEmpty());

	istd::TUniqueInterfacePtr<i2d::ICalibration2d> calibrationPtr = imt2d::CCalibrationConverters::CreateCalibration(sdlCalibration);
	QVERIFY(calibrationPtr.IsValid());

	i2d::CVector2d position;
	QVERIFY(calibrationPtr->GetPositionAt(i2d::CVector2d(3.0, 4.0), position));
	QVERIFY(IsNear(position, i2d::CVector2d(3.0, 4.0)));
}


void CCalibrationConvertersTest::testAreasAndUnits()
{
	const i2d::CRectangle argumentArea(-10.0, -20.0, 100.0, 200.0);
	const imath::CGeneralUnitInfo argumentUnit(imath::IUnitInfo::UT_UNKNOWN, "mm", 1.0);
	const imath::CGeneralUnitInfo resultUnit(imath::IUnitInfo::UT_UNKNOWN, "px", 0.5);

	icalib::CAffineCalibration2d calibration(s_affine);
	calibration.SetArgumentArea(&argumentArea);
	calibration.SetArgumentUnitInfo(&argumentUnit);
	calibration.SetResultUnitInfo(&resultUnit);

	sdl::V1_0::imt2d::CCalibration2d sdlCalibration;
	QVERIFY(imt2d::CCalibrationConverters::ToSdlCalibration("calib", &calibration, sdlCalibration));
	QVERIFY(sdlCalibration.argumentArea);
	QCOMPARE(*sdlCalibration.argumentArea->topLeft->x, -10.0);
	QCOMPARE(*sdlCalibration.argumentArea->bottomRight->y, 180.0);
	QVERIFY(!sdlCalibration.resultArea);
	QCOMPARE(*sdlCalibration.argumentUnit->unitName, QStringLiteral("mm"));
	QCOMPARE(*sdlCalibration.resultUnit->unitName, QStringLiteral("px"));
	QCOMPARE(*sdlCalibration.resultUnit->displayMultiplicationFactor, 0.5);

	imath::CGeneralUnitInfo unitInfo;
	QVERIFY(imt2d::CCalibrationConverters::FromSdlUnitInfo(*sdlCalibration.resultUnit, unitInfo));
	QCOMPARE(unitInfo.GetUnitName(), QStringLiteral("px"));
	QCOMPARE(unitInfo.GetDisplayMultiplicationFactor(), 0.5);
}


void CCalibrationConvertersTest::testIncompleteModel()
{
	sdl::V1_0::imt2d::CPerspectiveCalibration2d sdlPerspective;
	imt2d::CCalibrationConverters::ToSdlAffine(s_perspectiveAffinePart, sdlPerspective.affinePart.emplace());
	QVERIFY(!imt2d::CCalibrationConverters::CreateCalibration(sdl::V1_0::imt2d::CalibrationModel(sdlPerspective)).IsValid());

	sdl::V1_0::imt2d::CTransform2d sdlTransform;
	i2d::CAffine2d affine;
	QVERIFY(!imt2d::CCalibrationConverters::FromSdlAffine(sdlTransform, affine));
}


I_ADD_TEST(CCalibrationConvertersTest);


