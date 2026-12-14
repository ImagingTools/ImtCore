// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imt2d/CGeometryConverters.h>


namespace imt2d
{


// public static methods

bool CGeometryConverters::FromSdlPoint(const sdl::V1_0::imt2d::CPoint2d& sdlPoint, i2d::CVector2d& point)
{
	if (!sdlPoint.x || !sdlPoint.y){
		return false;
	}

	point = i2d::CVector2d(*sdlPoint.x, *sdlPoint.y);

	return true;
}


void CGeometryConverters::ToSdlPoint(const i2d::CVector2d& point, sdl::V1_0::imt2d::CPoint2d& sdlPoint)
{
	sdlPoint.x = point.GetX();
	sdlPoint.y = point.GetY();
}


bool CGeometryConverters::FromSdlPosition(const sdl::V1_0::imt2d::CPoint2d& sdlPoint, i2d::CPosition2d& position)
{
	i2d::CVector2d point;
	if (!FromSdlPoint(sdlPoint, point)){
		return false;
	}

	position.SetPosition(point);

	return true;
}


void CGeometryConverters::ToSdlPosition(const i2d::CPosition2d& position, sdl::V1_0::imt2d::CPoint2d& sdlPoint)
{
	ToSdlPoint(position.GetPosition(), sdlPoint);
}


bool CGeometryConverters::FromSdlLine(const sdl::V1_0::imt2d::CLine2d& sdlLine, i2d::CLine2d& line)
{
	i2d::CVector2d point1;
	i2d::CVector2d point2;
	if (!sdlLine.point1 || !sdlLine.point2 || !FromSdlPoint(*sdlLine.point1, point1) || !FromSdlPoint(*sdlLine.point2, point2)){
		return false;
	}

	line = i2d::CLine2d(point1, point2);

	return true;
}


void CGeometryConverters::ToSdlLine(const i2d::CLine2d& line, sdl::V1_0::imt2d::CLine2d& sdlLine)
{
	ToSdlPoint(line.GetPoint1(), sdlLine.point1.emplace());
	ToSdlPoint(line.GetPoint2(), sdlLine.point2.emplace());
}


bool CGeometryConverters::FromSdlPolyline(const sdl::V1_0::imt2d::CPolyline2d& sdlPolyline, i2d::CPolyline& polyline)
{
	i2d::CPolyline result;
	if (!FromSdlPointList(sdlPolyline.points, result)){
		return false;
	}

	result.SetClosed(false);
	polyline = result;

	return true;
}


void CGeometryConverters::ToSdlPolyline(const i2d::CPolyline& polyline, sdl::V1_0::imt2d::CPolyline2d& sdlPolyline)
{
	ToSdlPointList(polyline, sdlPolyline.points);
}


bool CGeometryConverters::FromSdlPolygon(const sdl::V1_0::imt2d::CPolygon2d& sdlPolygon, i2d::CPolygon& polygon)
{
	if (sdlPolygon.isClosed && !*sdlPolygon.isClosed){
		return false;
	}

	i2d::CPolygon result;
	if (!FromSdlPointList(sdlPolygon.points, result)){
		return false;
	}

	polygon = result;

	return true;
}


void CGeometryConverters::ToSdlPolygon(const i2d::CPolygon& polygon, sdl::V1_0::imt2d::CPolygon2d& sdlPolygon)
{
	ToSdlPointList(polygon, sdlPolygon.points);
	sdlPolygon.isClosed = true;
}


bool CGeometryConverters::FromSdlPolygon(const sdl::V1_0::imt2d::CPolygon2d& sdlPolygon, i2d::CPolyline& polyline)
{
	i2d::CPolyline result;
	if (!FromSdlPointList(sdlPolygon.points, result)){
		return false;
	}

	result.SetClosed(sdlPolygon.isClosed.value_or(true));
	polyline = result;

	return true;
}


void CGeometryConverters::ToSdlPolygon(const i2d::CPolyline& polyline, sdl::V1_0::imt2d::CPolygon2d& sdlPolygon)
{
	ToSdlPointList(polyline, sdlPolygon.points);
	sdlPolygon.isClosed = polyline.IsClosed();
}


bool CGeometryConverters::FromSdlRectangle(const sdl::V1_0::imt2d::CRectangle2d& sdlRectangle, i2d::CRectangle& rectangle)
{
	i2d::CVector2d topLeft;
	i2d::CVector2d bottomRight;
	if (		!sdlRectangle.topLeft ||
				!sdlRectangle.bottomRight ||
				!FromSdlPoint(*sdlRectangle.topLeft, topLeft) ||
				!FromSdlPoint(*sdlRectangle.bottomRight, bottomRight)){
		return false;
	}

	rectangle = i2d::CRectangle(topLeft, bottomRight);

	return true;
}


void CGeometryConverters::ToSdlRectangle(const i2d::CRectangle& rectangle, sdl::V1_0::imt2d::CRectangle2d& sdlRectangle)
{
	ToSdlPoint(rectangle.GetLeftTop(), sdlRectangle.topLeft.emplace());
	ToSdlPoint(rectangle.GetRightBottom(), sdlRectangle.bottomRight.emplace());
}


bool CGeometryConverters::FromSdlCircle(const sdl::V1_0::imt2d::CCircle& sdlCircle, i2d::CCircle& circle)
{
	i2d::CVector2d center;
	if (!sdlCircle.center || !sdlCircle.radius || !FromSdlPoint(*sdlCircle.center, center)){
		return false;
	}

	circle = i2d::CCircle(*sdlCircle.radius, center);

	return true;
}


void CGeometryConverters::ToSdlCircle(const i2d::CCircle& circle, sdl::V1_0::imt2d::CCircle& sdlCircle)
{
	ToSdlPoint(circle.GetPosition(), sdlCircle.center.emplace());
	sdlCircle.radius = circle.GetRadius();
}


bool CGeometryConverters::FromSdlAnnulus(const sdl::V1_0::imt2d::CAnnulus& sdlAnnulus, i2d::CAnnulus& annulus)
{
	i2d::CVector2d center;
	if (		!sdlAnnulus.center ||
				!sdlAnnulus.innerRadius ||
				!sdlAnnulus.outerRadius ||
				!FromSdlPoint(*sdlAnnulus.center, center)){
		return false;
	}

	annulus = i2d::CAnnulus(center, *sdlAnnulus.innerRadius, *sdlAnnulus.outerRadius);

	return true;
}


void CGeometryConverters::ToSdlAnnulus(const i2d::CAnnulus& annulus, sdl::V1_0::imt2d::CAnnulus& sdlAnnulus)
{
	ToSdlPoint(annulus.GetPosition(), sdlAnnulus.center.emplace());
	sdlAnnulus.innerRadius = annulus.GetInnerRadius();
	sdlAnnulus.outerRadius = annulus.GetOuterRadius();
}


bool CGeometryConverters::FromSdlAnnulusSegment(const sdl::V1_0::imt2d::CAnnulusSegment& sdlSegment, i2d::CAnnulusSegment& segment)
{
	i2d::CVector2d center;
	if (		!sdlSegment.center ||
				!sdlSegment.innerRadius ||
				!sdlSegment.outerRadius ||
				!sdlSegment.beginAngle ||
				!sdlSegment.endAngle ||
				!FromSdlPoint(*sdlSegment.center, center)){
		return false;
	}

	segment = i2d::CAnnulusSegment(
				center,
				*sdlSegment.innerRadius,
				*sdlSegment.outerRadius,
				*sdlSegment.beginAngle,
				*sdlSegment.endAngle);

	return true;
}


void CGeometryConverters::ToSdlAnnulusSegment(const i2d::CAnnulusSegment& segment, sdl::V1_0::imt2d::CAnnulusSegment& sdlSegment)
{
	ToSdlPoint(segment.GetPosition(), sdlSegment.center.emplace());
	sdlSegment.innerRadius = segment.GetInnerRadius();
	sdlSegment.outerRadius = segment.GetOuterRadius();
	sdlSegment.beginAngle = segment.GetBeginAngle();
	sdlSegment.endAngle = segment.GetEndAngle();
}


bool CGeometryConverters::FromSdlOrientedCircle(const sdl::V1_0::imt2d::COrientedCircle& sdlCircle, i2d::COrientedCircle& circle)
{
	i2d::CVector2d center;
	if (		!sdlCircle.center ||
				!sdlCircle.radius ||
				!sdlCircle.isOrientedOutside ||
				!FromSdlPoint(*sdlCircle.center, center)){
		return false;
	}

	circle = i2d::COrientedCircle(*sdlCircle.radius, center, *sdlCircle.isOrientedOutside);

	return true;
}


void CGeometryConverters::ToSdlOrientedCircle(const i2d::COrientedCircle& circle, sdl::V1_0::imt2d::COrientedCircle& sdlCircle)
{
	ToSdlPoint(circle.GetPosition(), sdlCircle.center.emplace());
	sdlCircle.radius = circle.GetRadius();
	sdlCircle.isOrientedOutside = circle.IsOrientedOutside();
}


bool CGeometryConverters::FromSdlAffine(const sdl::V1_0::imt2d::CAffine2d& sdlAffine, i2d::CAffine2d& affine)
{
	i2d::CVector2d axisX;
	i2d::CVector2d axisY;
	i2d::CVector2d translation;
	if (		!sdlAffine.axisX ||
				!sdlAffine.axisY ||
				!sdlAffine.translation ||
				!FromSdlPoint(*sdlAffine.axisX, axisX) ||
				!FromSdlPoint(*sdlAffine.axisY, axisY) ||
				!FromSdlPoint(*sdlAffine.translation, translation)){
		return false;
	}

	affine = i2d::CAffine2d(i2d::CMatrix2d(axisX, axisY), translation);

	return true;
}


void CGeometryConverters::ToSdlAffine(const i2d::CAffine2d& affine, sdl::V1_0::imt2d::CAffine2d& sdlAffine)
{
	const i2d::CMatrix2d& deform = affine.GetDeformMatrix();

	ToSdlPoint(deform.GetAxisX(), sdlAffine.axisX.emplace());
	ToSdlPoint(deform.GetAxisY(), sdlAffine.axisY.emplace());
	ToSdlPoint(affine.GetTranslation(), sdlAffine.translation.emplace());
}


bool CGeometryConverters::FromSdlParallelogram(const sdl::V1_0::imt2d::CAffine2d& sdlAffine, i2d::CParallelogram& parallelogram)
{
	i2d::CAffine2d transform;
	if (!FromSdlAffine(sdlAffine, transform)){
		return false;
	}

	parallelogram.SetTransform(transform);

	return true;
}


void CGeometryConverters::ToSdlParallelogram(const i2d::CParallelogram& parallelogram, sdl::V1_0::imt2d::CAffine2d& sdlAffine)
{
	ToSdlAffine(parallelogram.GetTransform(), sdlAffine);
}


bool CGeometryConverters::FromSdlAffineTransformation(const sdl::V1_0::imt2d::CAffine2d& sdlAffine, i2d::CAffineTransformation2d& transformation)
{
	i2d::CAffine2d affine;
	if (!FromSdlAffine(sdlAffine, affine)){
		return false;
	}

	transformation.SetTransformation(affine);

	return true;
}


void CGeometryConverters::ToSdlAffineTransformation(const i2d::CAffineTransformation2d& transformation, sdl::V1_0::imt2d::CAffine2d& sdlAffine)
{
	ToSdlAffine(transformation.GetTransformation(), sdlAffine);
}


bool CGeometryConverters::FromSdlSpline(const sdl::V1_0::imt2d::CSpline2d& sdlSpline, i2d::CSpline& spline)
{
	i2d::CSpline result;
	if (!FromSdlPointList(sdlSpline.points, result)){
		return false;
	}

	return spline.CopyFrom(result);
}


void CGeometryConverters::ToSdlSpline(const i2d::CSpline& spline, sdl::V1_0::imt2d::CSpline2d& sdlSpline)
{
	ToSdlPointList(spline, sdlSpline.points);
}


bool CGeometryConverters::FromSdlTubePolyline(const sdl::V1_0::imt2d::CTubePolyline2d& sdlPolyline, i2d::CTubePolyline& polyline)
{
	if (!sdlPolyline.nodes){
		return false;
	}

	i2d::CTubePolyline result;
	for (const istd::TNullableValue<sdl::V1_0::imt2d::CTubeNode>& sdlNode : *sdlPolyline.nodes){
		i2d::CVector2d point;
		if (		!sdlNode ||
					!sdlNode->point ||
					!sdlNode->tubeMin ||
					!sdlNode->tubeMax ||
					!FromSdlPoint(*sdlNode->point, point)){
			return false;
		}

		result.InsertNode(point);
		result.GetTNodeDataRef(result.GetNodesCount() - 1).SetTubeRange(istd::CRange(*sdlNode->tubeMin, *sdlNode->tubeMax));
	}

	// TDataNodePolyline::CopyFrom takes the nodes and their data, not the closed flag
	if (!polyline.CopyFrom(result)){
		return false;
	}

	polyline.SetClosed(sdlPolyline.isClosed.value_or(false));

	return true;
}


void CGeometryConverters::ToSdlTubePolyline(const i2d::CTubePolyline& polyline, sdl::V1_0::imt2d::CTubePolyline2d& sdlPolyline)
{
	imtsdl::TElementList<sdl::V1_0::imt2d::CTubeNode>& nodeList = sdlPolyline.nodes.emplace();
	nodeList.clear();

	const int nodesCount = polyline.GetNodesCount();
	for (int nodeIndex = 0; nodeIndex < nodesCount; ++nodeIndex){
		const istd::CRange& range = polyline.GetTNodeData(nodeIndex).GetTubeRange();

		sdl::V1_0::imt2d::CTubeNode sdlNode;
		ToSdlPoint(polyline.GetNodePos(nodeIndex), sdlNode.point.emplace());
		sdlNode.tubeMin = range.GetMinValue();
		sdlNode.tubeMax = range.GetMaxValue();
		nodeList.append(sdlNode);
	}

	sdlPolyline.isClosed = polyline.IsClosed();
}


// private static methods

bool CGeometryConverters::FromSdlPointList(
			const istd::TNullableValue<imtsdl::TElementList<sdl::V1_0::imt2d::CPoint2d>>& sdlPoints,
			i2d::CPolypoint& polypoint)
{
	if (!sdlPoints){
		return false;
	}

	polypoint.Clear();

	for (const istd::TNullableValue<sdl::V1_0::imt2d::CPoint2d>& sdlPoint : *sdlPoints){
		i2d::CVector2d point;
		if (!sdlPoint || !FromSdlPoint(*sdlPoint, point)){
			return false;
		}

		polypoint.InsertNode(point);
	}

	return true;
}


void CGeometryConverters::ToSdlPointList(
			const i2d::CPolypoint& polypoint,
			istd::TNullableValue<imtsdl::TElementList<sdl::V1_0::imt2d::CPoint2d>>& sdlPoints)
{
	imtsdl::TElementList<sdl::V1_0::imt2d::CPoint2d>& pointList = sdlPoints.emplace();
	pointList.clear();

	const int nodesCount = polypoint.GetNodesCount();
	for (int nodeIndex = 0; nodeIndex < nodesCount; ++nodeIndex){
		sdl::V1_0::imt2d::CPoint2d sdlPoint;
		ToSdlPoint(polypoint.GetNodePos(nodeIndex), sdlPoint);
		pointList.append(sdlPoint);
	}
}


} // namespace imt2d


