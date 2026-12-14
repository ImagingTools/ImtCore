// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

// ACF includes
#include <i2d/CVector2d.h>
#include <i2d/CPosition2d.h>
#include <i2d/CLine2d.h>
#include <i2d/CPolyline.h>
#include <i2d/CPolygon.h>
#include <i2d/CRectangle.h>
#include <i2d/CCircle.h>
#include <i2d/CAnnulus.h>
#include <i2d/CAnnulusSegment.h>
#include <i2d/COrientedCircle.h>
#include <i2d/CAffine2d.h>
#include <i2d/CParallelogram.h>
#include <i2d/CAffineTransformation2d.h>
#include <i2d/CSpline.h>
#include <i2d/CTubePolyline.h>

// Generated includes
#include <GeneratedFiles/imt2dsdl/SDL/1.0/CPP/Geometry.h>


namespace imt2d
{

/**
	Conversion between the geometry of ACF (i2d) and the SDL types of Geometry.sdl.
	The From* functions return false if a required field of the SDL object is missing; the i2d object is then unchanged.
	Angles are radians in both models.
*/
class CGeometryConverters
{
public:
	CGeometryConverters() = delete;

	static bool FromSdlPoint(const sdl::V1_0::imt2d::CPoint2d& sdlPoint, i2d::CVector2d& point);
	static void ToSdlPoint(const i2d::CVector2d& point, sdl::V1_0::imt2d::CPoint2d& sdlPoint);

	static bool FromSdlPosition(const sdl::V1_0::imt2d::CPoint2d& sdlPoint, i2d::CPosition2d& position);
	static void ToSdlPosition(const i2d::CPosition2d& position, sdl::V1_0::imt2d::CPoint2d& sdlPoint);

	static bool FromSdlLine(const sdl::V1_0::imt2d::CLine2d& sdlLine, i2d::CLine2d& line);
	static void ToSdlLine(const i2d::CLine2d& line, sdl::V1_0::imt2d::CLine2d& sdlLine);

	static bool FromSdlPolyline(const sdl::V1_0::imt2d::CPolyline2d& sdlPolyline, i2d::CPolyline& polyline);
	static void ToSdlPolyline(const i2d::CPolyline& polyline, sdl::V1_0::imt2d::CPolyline2d& sdlPolyline);

	/**
		A polygon of the SDL model is closed or open (isClosed): as i2d::CPolygon only a closed one is taken.
	*/
	static bool FromSdlPolygon(const sdl::V1_0::imt2d::CPolygon2d& sdlPolygon, i2d::CPolygon& polygon);
	static void ToSdlPolygon(const i2d::CPolygon& polygon, sdl::V1_0::imt2d::CPolygon2d& sdlPolygon);

	/**
		Open or closed polygon of the SDL model as i2d::CPolyline (IsClosed() as isClosed).
	*/
	static bool FromSdlPolygon(const sdl::V1_0::imt2d::CPolygon2d& sdlPolygon, i2d::CPolyline& polyline);
	static void ToSdlPolygon(const i2d::CPolyline& polyline, sdl::V1_0::imt2d::CPolygon2d& sdlPolygon);

	static bool FromSdlRectangle(const sdl::V1_0::imt2d::CRectangle2d& sdlRectangle, i2d::CRectangle& rectangle);
	static void ToSdlRectangle(const i2d::CRectangle& rectangle, sdl::V1_0::imt2d::CRectangle2d& sdlRectangle);

	static bool FromSdlCircle(const sdl::V1_0::imt2d::CCircle& sdlCircle, i2d::CCircle& circle);
	static void ToSdlCircle(const i2d::CCircle& circle, sdl::V1_0::imt2d::CCircle& sdlCircle);

	static bool FromSdlAnnulus(const sdl::V1_0::imt2d::CAnnulus& sdlAnnulus, i2d::CAnnulus& annulus);
	static void ToSdlAnnulus(const i2d::CAnnulus& annulus, sdl::V1_0::imt2d::CAnnulus& sdlAnnulus);

	static bool FromSdlAnnulusSegment(const sdl::V1_0::imt2d::CAnnulusSegment& sdlSegment, i2d::CAnnulusSegment& segment);
	static void ToSdlAnnulusSegment(const i2d::CAnnulusSegment& segment, sdl::V1_0::imt2d::CAnnulusSegment& sdlSegment);

	static bool FromSdlOrientedCircle(const sdl::V1_0::imt2d::COrientedCircle& sdlCircle, i2d::COrientedCircle& circle);
	static void ToSdlOrientedCircle(const i2d::COrientedCircle& circle, sdl::V1_0::imt2d::COrientedCircle& sdlCircle);

	static bool FromSdlAffine(const sdl::V1_0::imt2d::CAffine2d& sdlAffine, i2d::CAffine2d& affine);
	static void ToSdlAffine(const i2d::CAffine2d& affine, sdl::V1_0::imt2d::CAffine2d& sdlAffine);

	static bool FromSdlParallelogram(const sdl::V1_0::imt2d::CAffine2d& sdlAffine, i2d::CParallelogram& parallelogram);
	static void ToSdlParallelogram(const i2d::CParallelogram& parallelogram, sdl::V1_0::imt2d::CAffine2d& sdlAffine);

	static bool FromSdlAffineTransformation(const sdl::V1_0::imt2d::CAffine2d& sdlAffine, i2d::CAffineTransformation2d& transformation);
	static void ToSdlAffineTransformation(const i2d::CAffineTransformation2d& transformation, sdl::V1_0::imt2d::CAffine2d& sdlAffine);

	static bool FromSdlSpline(const sdl::V1_0::imt2d::CSpline2d& sdlSpline, i2d::CSpline& spline);
	static void ToSdlSpline(const i2d::CSpline& spline, sdl::V1_0::imt2d::CSpline2d& sdlSpline);

	/**
		Tube polyline: the nodes with their tube ranges (i2d::CTubeNode) and the closed flag.
	*/
	static bool FromSdlTubePolyline(const sdl::V1_0::imt2d::CTubePolyline2d& sdlPolyline, i2d::CTubePolyline& polyline);
	static void ToSdlTubePolyline(const i2d::CTubePolyline& polyline, sdl::V1_0::imt2d::CTubePolyline2d& sdlPolyline);

private:
	static bool FromSdlPointList(
				const istd::TNullableValue<imtsdl::TElementList<sdl::V1_0::imt2d::CPoint2d>>& sdlPoints,
				i2d::CPolypoint& polypoint);
	static void ToSdlPointList(
				const i2d::CPolypoint& polypoint,
				istd::TNullableValue<imtsdl::TElementList<sdl::V1_0::imt2d::CPoint2d>>& sdlPoints);
};


} // namespace imt2d


