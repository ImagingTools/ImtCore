// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

// Qt includes
#include <QtCore/QObject>


class CBitmapTileGeneratorTest: public QObject
{
	Q_OBJECT

private Q_SLOTS:
	void testLevels();
	void testGrayTilesAndReduction();
	void testReductionAtOddSize();
	void testWindow();
	void testColor();
	void testInvalidTiles();
	void testLookupTable();
	void testParseTileRequest();
	void testServiceTiles();
	void testServiceFillsSdlSource();
	void testServiceTileRequest();
	void testServiceLookupTable();
	void testParseWindow();
	void testEncodeTile();
};


