// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

// Qt includes
#include <QtCore/QObject>


/**
	Tests of imt2d::CCalibrationConverters. The reference values are computed with the classes of AcfSln icalib;
	Tests/QmlTest/imtcontrols/tst_GraphicsCalibration2d.qml checks the QML GraphicsCalibration2d against the same values.
*/
class CCalibrationConvertersTest: public QObject
{
	Q_OBJECT

private Q_SLOTS:
	void testAffineRoundTrip();
	void testAffineReference();
	void testPerspectiveReference();
	void testLensReference();
	void testAffineChain();
	void testLutGrid();
	void testNoneCalibration();
	void testAreasAndUnits();
	void testIncompleteModel();
};


