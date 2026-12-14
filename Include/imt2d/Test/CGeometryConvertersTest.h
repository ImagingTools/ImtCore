// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

// Qt includes
#include <QtCore/QObject>


class CGeometryConvertersTest: public QObject
{
	Q_OBJECT

private Q_SLOTS:
	void testPointRoundTrip();
	void testLineRoundTrip();
	void testPolylineRoundTrip();
	void testPolygonRoundTrip();
	void testOpenPolygonAsPolyline();
	void testRectangleRoundTrip();
	void testCircleRoundTrip();
	void testAnnulusRoundTrip();
	void testAnnulusSegmentRoundTrip();
	void testOrientedCircleRoundTrip();
	void testParallelogramRoundTrip();
	void testAffineTransformationRoundTrip();
	void testSplineRoundTrip();
	void testTubePolylineRoundTrip();
	void testMissingFields();
};


