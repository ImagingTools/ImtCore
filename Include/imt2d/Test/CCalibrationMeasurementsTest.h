// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

// Qt includes
#include <QtCore/QObject>


/**
	Tests of imt2d::CCalibrationMeasurements: exact positions and distances with the icalib calibrations.
*/
class CCalibrationMeasurementsTest: public QObject
{
	Q_OBJECT

private Q_SLOTS:
	void testAffinePositions();
	void testAffineDistances();
	void testLutMeasurements();
	void testResultUnit();
};


