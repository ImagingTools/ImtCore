// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CGeometryConvertersTest.h"

// Qt includes
#include <QtTest/QtTest>

// ACF includes
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imt2d/imt2d.h>


void CGeometryConvertersTest::testPointRoundTrip()
{
	const i2d::CVector2d input(1.5, -2.25);

	sdl::V1_0::imt2d::CPoint2d sdlPoint;
	imt2d::CGeometryConverters::ToSdlPoint(input, sdlPoint);
	QCOMPARE(*sdlPoint.x, 1.5);
	QCOMPARE(*sdlPoint.y, -2.25);

	i2d::CVector2d output;
	QVERIFY(imt2d::CGeometryConverters::FromSdlPoint(sdlPoint, output));
	QCOMPARE(output.GetX(), input.GetX());
	QCOMPARE(output.GetY(), input.GetY());
}


void CGeometryConvertersTest::testLineRoundTrip()
{
	const i2d::CLine2d input(1.0, 2.0, 3.0, 4.0);

	sdl::V1_0::imt2d::CLine2d sdlLine;
	imt2d::CGeometryConverters::ToSdlLine(input, sdlLine);

	i2d::CLine2d output;
	QVERIFY(imt2d::CGeometryConverters::FromSdlLine(sdlLine, output));
	QCOMPARE(output.GetPoint1().GetX(), 1.0);
	QCOMPARE(output.GetPoint1().GetY(), 2.0);
	QCOMPARE(output.GetPoint2().GetX(), 3.0);
	QCOMPARE(output.GetPoint2().GetY(), 4.0);
}


void CGeometryConvertersTest::testPolylineRoundTrip()
{
	i2d::CPolyline input;
	input.InsertNode(i2d::CVector2d(0.0, 0.0));
	input.InsertNode(i2d::CVector2d(10.0, 0.0));
	input.InsertNode(i2d::CVector2d(10.0, 5.0));

	sdl::V1_0::imt2d::CPolyline2d sdlPolyline;
	imt2d::CGeometryConverters::ToSdlPolyline(input, sdlPolyline);
	QVERIFY(sdlPolyline.points);
	QCOMPARE(sdlPolyline.points->size(), 3);

	i2d::CPolyline output;
	QVERIFY(imt2d::CGeometryConverters::FromSdlPolyline(sdlPolyline, output));
	QCOMPARE(output.GetNodesCount(), 3);
	QVERIFY(!output.IsClosed());
	QCOMPARE(output.GetNodePos(2).GetX(), 10.0);
	QCOMPARE(output.GetNodePos(2).GetY(), 5.0);

	// Converting again replaces the points
	imt2d::CGeometryConverters::ToSdlPolyline(input, sdlPolyline);
	QCOMPARE(sdlPolyline.points->size(), 3);
}


void CGeometryConvertersTest::testPolygonRoundTrip()
{
	i2d::CPolygon input;
	input.InsertNode(i2d::CVector2d(0.0, 0.0));
	input.InsertNode(i2d::CVector2d(4.0, 0.0));
	input.InsertNode(i2d::CVector2d(4.0, 3.0));
	input.InsertNode(i2d::CVector2d(0.0, 3.0));

	sdl::V1_0::imt2d::CPolygon2d sdlPolygon;
	imt2d::CGeometryConverters::ToSdlPolygon(input, sdlPolygon);
	QVERIFY(sdlPolygon.isClosed);
	QVERIFY(*sdlPolygon.isClosed);

	i2d::CPolygon output;
	QVERIFY(imt2d::CGeometryConverters::FromSdlPolygon(sdlPolygon, output));
	QCOMPARE(output.GetNodesCount(), 4);
	QCOMPARE(output.GetNodePos(3).GetY(), 3.0);
	QCOMPARE(output.GetArea(), 12.0);
}


void CGeometryConvertersTest::testOpenPolygonAsPolyline()
{
	i2d::CPolyline input;
	input.InsertNode(i2d::CVector2d(0.0, 0.0));
	input.InsertNode(i2d::CVector2d(1.0, 1.0));
	input.SetClosed(false);

	sdl::V1_0::imt2d::CPolygon2d sdlPolygon;
	imt2d::CGeometryConverters::ToSdlPolygon(input, sdlPolygon);
	QVERIFY(!*sdlPolygon.isClosed);

	// An open polygon is no i2d::CPolygon
	i2d::CPolygon polygon;
	QVERIFY(!imt2d::CGeometryConverters::FromSdlPolygon(sdlPolygon, polygon));

	i2d::CPolyline output;
	QVERIFY(imt2d::CGeometryConverters::FromSdlPolygon(sdlPolygon, output));
	QVERIFY(!output.IsClosed());
	QCOMPARE(output.GetNodesCount(), 2);

	input.SetClosed(true);
	imt2d::CGeometryConverters::ToSdlPolygon(input, sdlPolygon);
	QVERIFY(imt2d::CGeometryConverters::FromSdlPolygon(sdlPolygon, output));
	QVERIFY(output.IsClosed());
}


void CGeometryConvertersTest::testRectangleRoundTrip()
{
	const i2d::CRectangle input(1.0, 2.0, 30.0, 40.0);

	sdl::V1_0::imt2d::CRectangle2d sdlRectangle;
	imt2d::CGeometryConverters::ToSdlRectangle(input, sdlRectangle);
	QCOMPARE(*sdlRectangle.topLeft->x, 1.0);
	QCOMPARE(*sdlRectangle.topLeft->y, 2.0);
	QCOMPARE(*sdlRectangle.bottomRight->x, 31.0);
	QCOMPARE(*sdlRectangle.bottomRight->y, 42.0);

	i2d::CRectangle output;
	QVERIFY(imt2d::CGeometryConverters::FromSdlRectangle(sdlRectangle, output));
	QCOMPARE(output.GetLeft(), 1.0);
	QCOMPARE(output.GetTop(), 2.0);
	QCOMPARE(output.GetWidth(), 30.0);
	QCOMPARE(output.GetHeight(), 40.0);
}


void CGeometryConvertersTest::testCircleRoundTrip()
{
	const i2d::CCircle input(5.0, i2d::CVector2d(10.0, 20.0));

	sdl::V1_0::imt2d::CCircle sdlCircle;
	imt2d::CGeometryConverters::ToSdlCircle(input, sdlCircle);

	i2d::CCircle output;
	QVERIFY(imt2d::CGeometryConverters::FromSdlCircle(sdlCircle, output));
	QCOMPARE(output.GetRadius(), 5.0);
	QCOMPARE(output.GetPosition().GetX(), 10.0);
	QCOMPARE(output.GetPosition().GetY(), 20.0);
}


void CGeometryConvertersTest::testAnnulusRoundTrip()
{
	const i2d::CAnnulus input(i2d::CVector2d(1.0, 2.0), 3.0, 4.0);

	sdl::V1_0::imt2d::CAnnulus sdlAnnulus;
	imt2d::CGeometryConverters::ToSdlAnnulus(input, sdlAnnulus);

	i2d::CAnnulus output;
	QVERIFY(imt2d::CGeometryConverters::FromSdlAnnulus(sdlAnnulus, output));
	QCOMPARE(output.GetInnerRadius(), 3.0);
	QCOMPARE(output.GetOuterRadius(), 4.0);
	QCOMPARE(output.GetPosition().GetX(), 1.0);
	QCOMPARE(output.GetPosition().GetY(), 2.0);
}


void CGeometryConvertersTest::testAnnulusSegmentRoundTrip()
{
	const i2d::CAnnulusSegment input(i2d::CVector2d(1.0, 2.0), 3.0, 4.0, -0.5, 2.0);

	sdl::V1_0::imt2d::CAnnulusSegment sdlSegment;
	imt2d::CGeometryConverters::ToSdlAnnulusSegment(input, sdlSegment);

	i2d::CAnnulusSegment output;
	QVERIFY(imt2d::CGeometryConverters::FromSdlAnnulusSegment(sdlSegment, output));
	QCOMPARE(output.GetInnerRadius(), 3.0);
	QCOMPARE(output.GetOuterRadius(), 4.0);
	QCOMPARE(output.GetBeginAngle(), input.GetBeginAngle());
	QCOMPARE(output.GetEndAngle(), input.GetEndAngle());
	QCOMPARE(output.GetPosition().GetY(), 2.0);
}


void CGeometryConvertersTest::testOrientedCircleRoundTrip()
{
	const i2d::COrientedCircle input(5.0, i2d::CVector2d(1.0, -2.0), false);

	sdl::V1_0::imt2d::COrientedCircle sdlCircle;
	imt2d::CGeometryConverters::ToSdlOrientedCircle(input, sdlCircle);
	QVERIFY(sdlCircle.isOrientedOutside.has_value());
	QCOMPARE(*sdlCircle.isOrientedOutside, false);

	i2d::COrientedCircle output;
	QVERIFY(imt2d::CGeometryConverters::FromSdlOrientedCircle(sdlCircle, output));
	QCOMPARE(output.GetRadius(), 5.0);
	QCOMPARE(output.GetPosition().GetY(), -2.0);
	QCOMPARE(output.IsOrientedOutside(), false);
}


void CGeometryConvertersTest::testParallelogramRoundTrip()
{
	i2d::CParallelogram input;
	input.SetTransform(i2d::CAffine2d(i2d::CMatrix2d(i2d::CVector2d(10.0, 2.0), i2d::CVector2d(-1.0, 5.0)), i2d::CVector2d(3.0, 4.0)));

	sdl::V1_0::imt2d::CAffine2d sdlAffine;
	imt2d::CGeometryConverters::ToSdlParallelogram(input, sdlAffine);
	QCOMPARE(*sdlAffine.axisX->x, 10.0);
	QCOMPARE(*sdlAffine.axisY->y, 5.0);
	QCOMPARE(*sdlAffine.translation->x, 3.0);

	i2d::CParallelogram output;
	QVERIFY(imt2d::CGeometryConverters::FromSdlParallelogram(sdlAffine, output));
	QCOMPARE(output.GetTransform().GetDeformMatrix().GetAxisX().GetY(), 2.0);
	QCOMPARE(output.GetTransform().GetDeformMatrix().GetAxisY().GetX(), -1.0);
	QCOMPARE(output.GetTransform().GetTranslation().GetY(), 4.0);
}


void CGeometryConvertersTest::testAffineTransformationRoundTrip()
{
	const i2d::CAffineTransformation2d input(i2d::CAffine2d(i2d::CMatrix2d(i2d::CVector2d(0.0, 2.0), i2d::CVector2d(-2.0, 0.0)), i2d::CVector2d(7.0, 8.0)));

	sdl::V1_0::imt2d::CAffine2d sdlAffine;
	imt2d::CGeometryConverters::ToSdlAffineTransformation(input, sdlAffine);

	i2d::CAffineTransformation2d output;
	QVERIFY(imt2d::CGeometryConverters::FromSdlAffineTransformation(sdlAffine, output));
	const i2d::CAffine2d& transformation = output.GetTransformation();
	QCOMPARE(transformation.GetDeformMatrix().GetAxisX().GetY(), 2.0);
	QCOMPARE(transformation.GetDeformMatrix().GetAxisY().GetX(), -2.0);
	QCOMPARE(transformation.GetTranslation().GetX(), 7.0);

	sdl::V1_0::imt2d::CAffine2d incomplete;
	incomplete.axisX.emplace();
	QVERIFY(!imt2d::CGeometryConverters::FromSdlAffineTransformation(incomplete, output));
}


void CGeometryConvertersTest::testSplineRoundTrip()
{
	i2d::CSpline input;
	input.InsertNode(i2d::CVector2d(0.0, 0.0));
	input.InsertNode(i2d::CVector2d(10.0, 5.0));
	input.InsertNode(i2d::CVector2d(20.0, 0.0));

	sdl::V1_0::imt2d::CSpline2d sdlSpline;
	imt2d::CGeometryConverters::ToSdlSpline(input, sdlSpline);
	QCOMPARE(sdlSpline.points->size(), 3);

	i2d::CSpline output;
	QVERIFY(imt2d::CGeometryConverters::FromSdlSpline(sdlSpline, output));
	QCOMPARE(output.GetNodesCount(), 3);
	QCOMPARE(output.GetNodePos(1).GetY(), 5.0);
}


void CGeometryConvertersTest::testTubePolylineRoundTrip()
{
	i2d::CTubePolyline input;
	input.InsertNode(i2d::CVector2d(0.0, 0.0));
	input.InsertNode(i2d::CVector2d(10.0, 0.0));
	input.GetTNodeDataRef(1).SetTubeRange(istd::CRange(-3.0, 4.5));

	sdl::V1_0::imt2d::CTubePolyline2d sdlPolyline;
	imt2d::CGeometryConverters::ToSdlTubePolyline(input, sdlPolyline);
	QCOMPARE(sdlPolyline.nodes->size(), 2);
	QCOMPARE(*sdlPolyline.isClosed, false);

	i2d::CTubePolyline output;
	QVERIFY(imt2d::CGeometryConverters::FromSdlTubePolyline(sdlPolyline, output));
	QCOMPARE(output.GetNodesCount(), 2);
	QCOMPARE(output.GetNodePos(1).GetX(), 10.0);
	QCOMPARE(output.GetTNodeData(0).GetTubeRange().GetMinValue(), -10.0); // i2d::CTubeNode default
	QCOMPARE(output.GetTNodeData(1).GetTubeRange().GetMinValue(), -3.0);
	QCOMPARE(output.GetTNodeData(1).GetTubeRange().GetMaxValue(), 4.5);
	QVERIFY(!output.IsClosed());

	sdlPolyline.isClosed = true;
	QVERIFY(imt2d::CGeometryConverters::FromSdlTubePolyline(sdlPolyline, output));
	QVERIFY(output.IsClosed());
}


void CGeometryConvertersTest::testMissingFields()
{
	i2d::CCircle circle(5.0, i2d::CVector2d(1.0, 1.0));

	sdl::V1_0::imt2d::CCircle sdlCircle;
	sdlCircle.radius = 3.0;

	// Without the center nothing is taken
	QVERIFY(!imt2d::CGeometryConverters::FromSdlCircle(sdlCircle, circle));
	QCOMPARE(circle.GetRadius(), 5.0);

	sdl::V1_0::imt2d::CPolyline2d sdlPolyline;
	i2d::CPolyline polyline;
	QVERIFY(!imt2d::CGeometryConverters::FromSdlPolyline(sdlPolyline, polyline));
}


I_ADD_TEST(CGeometryConvertersTest);


