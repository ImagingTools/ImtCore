import QtQuick 2.12

import imtcontrols 1.0


/**
	An open spline through the nodes as iview::CSplineShape (i2d::CSpline): edited as the polyline, drawn as cubic
	Bezier segments, a segment is touched within the logical line width.
*/
PolygonShape {
	id: splineShape

	isPolyline: true
	isClosed: false

	property var segmentsCache: null
	onPointsChanged: segmentsCache = null

	// CSpline::SolveOpen
	function solveOpen(d, count){
		for(let i = 2; i < count - 1; i++){
			d[i] -= d[i - 1] / 4
		}
		d[count - 2] = (d[count - 2] * 8) / 15
		for(let i = count - 3; i > 1; i--){
			d[i] = ((d[i] - d[i + 1] * 0.5) * 8) / 15
		}
		d[1] = (d[1] - (count > 2 ? d[2] : 0) * 0.5) / 2
	}

	// CSpline::CalcAllSegments: the segment i from node i to node i + 1 as a * t^3 + b * t^2 + c * t + d
	function getSplineSegments(){
		if(segmentsCache){
			return segmentsCache
		}

		let nodesCount = points.length
		let segments = []
		if(nodesCount >= 2){
			let coeffX = []
			let coeffY = []
			for(let i = 0; i < nodesCount; i++){
				coeffX.push(0)
				coeffY.push(0)
			}
			for(let i = 1; i < nodesCount - 1; i++){
				coeffX[i] = (points[i + 1].x + points[i - 1].x - 2 * points[i].x) / 2
				coeffY[i] = (points[i + 1].y + points[i - 1].y - 2 * points[i].y) / 2
			}
			// the coefficients of the end nodes stay 0 (open spline)
			solveOpen(coeffX, nodesCount)
			solveOpen(coeffY, nodesCount)

			for(let i = 0; i < nodesCount - 1; i++){
				segments.push({
					"a": Qt.point(coeffX[i + 1] - coeffX[i], coeffY[i + 1] - coeffY[i]),
					"b": Qt.point(3 * coeffX[i], 3 * coeffY[i]),
					"c": Qt.point(points[i + 1].x - points[i].x - (coeffX[i + 1] + 2 * coeffX[i]),
								  points[i + 1].y - points[i].y - (coeffY[i + 1] + 2 * coeffY[i])),
					"d": points[i]
				})
			}
		}

		segmentsCache = segments

		return segments
	}

	// CSplineSegment::GetPointInSegment
	function getPointInSegment(segment, t){
		return Qt.point(((segment.a.x * t + segment.b.x) * t + segment.c.x) * t + segment.d.x,
						((segment.a.y * t + segment.b.y) * t + segment.c.y) * t + segment.d.y)
	}

	// The Bezier points of a segment: begin, control 1 (d + c / 3), control 2 (c + d + (b - c) / 3), end
	function getBezierPoints(segment){
		return [
			segment.d,
			Qt.point(segment.d.x + segment.c.x / 3, segment.d.y + segment.c.y / 3),
			Qt.point(segment.c.x + segment.d.x + (segment.b.x - segment.c.x) / 3, segment.c.y + segment.d.y + (segment.b.y - segment.c.y) / 3),
			getPointInSegment(segment, 1)
		]
	}

	// CSplineSegment::IsCloserThan: the bounding box of the Bezier points within distance, halved down to an area of 0.001
	function isSegmentCloserThan(segment, position, distance){
		let bezierPoints = getBezierPoints(segment)
		let left = bezierPoints[0].x
		let right = left
		let top = bezierPoints[0].y
		let bottom = top
		for(let i = 1; i < 4; i++){
			left = Math.min(left, bezierPoints[i].x)
			right = Math.max(right, bezierPoints[i].x)
			top = Math.min(top, bezierPoints[i].y)
			bottom = Math.max(bottom, bezierPoints[i].y)
		}

		if(left - distance < position.x && right + distance > position.x && top - distance < position.y && bottom + distance > position.y){
			if((right - left) * (bottom - top) < 0.001){
				return true
			}

			let a = segment.a
			let b = segment.b
			let c = segment.c
			let d = segment.d
			let first = {
				"a": Qt.point(a.x * 0.125, a.y * 0.125),
				"b": Qt.point(b.x * 0.25, b.y * 0.25),
				"c": Qt.point(c.x * 0.5, c.y * 0.5),
				"d": d
			}
			if(isSegmentCloserThan(first, position, distance)){
				return true
			}

			let second = {
				"a": Qt.point(a.x * 0.125, a.y * 0.125),
				"b": Qt.point(a.x * 0.375 + b.x * 0.25, a.y * 0.375 + b.y * 0.25),
				"c": Qt.point(a.x * 0.375 + (b.x + c.x) * 0.5, a.y * 0.375 + (b.y + c.y) * 0.5),
				"d": Qt.point(a.x * 0.125 + b.x * 0.25 + c.x * 0.5 + d.x, a.y * 0.125 + b.y * 0.25 + c.y * 0.5 + d.y)
			}

			return isSegmentCloserThan(second, position, distance)
		}

		return false
	}

	// CSplineShape::GetSegmentMiddle
	function getSegmentMiddle(index){
		let segments = getSplineSegments()
		if(index < 0 || index >= segments.length){
			return Qt.point(0, 0)
		}

		return getPointInSegment(segments[index], 0.5)
	}

	// CSplineShape::IsCurveTouched: in logical coordinates, the logical line width divided by the view scale
	function isCurveTouched(screenPosition){
		let segments = getSplineSegments()
		let distance = DesignScheme.logicalLineWidth / getViewScale()
		let position = getLogPosition(screenPosition)
		for(let i = 0; i < segments.length; i++){
			if(isSegmentCloserThan(segments[i], position, distance)){
				return true
			}
		}

		return false
	}

	function getViewScale(){
		let matrix = getScreenTransform().matrix

		return getApproxScale(matrix[0][0], matrix[0][1], matrix[1][0], matrix[1][1])
	}

	// CSplineShape::DrawCurve: the Bezier points through the screen transformation
	function addPath(ctx, isClosedPath){
		ctx.beginPath()
		let segments = getSplineSegments()
		if(segments.length === 0){
			if(points.length > 0){
				let point = getScreenPosition(points[0])
				ctx.moveTo(point.x, point.y)
			}

			return
		}

		let start = getScreenPosition(segments[0].d)
		ctx.moveTo(start.x, start.y)
		for(let i = 0; i < segments.length; i++){
			let bezierPoints = getBezierPoints(segments[i])
			let control1 = getScreenPosition(bezierPoints[1])
			let control2 = getScreenPosition(bezierPoints[2])
			let end = getScreenPosition(bezierPoints[3])
			ctx.bezierCurveTo(control1.x, control1.y, control2.x, control2.y, end.x, end.y)
		}
	}
}
