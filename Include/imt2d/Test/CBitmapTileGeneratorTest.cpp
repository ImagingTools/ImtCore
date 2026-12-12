// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CBitmapTileGeneratorTest.h"

// Qt includes
#include <QtTest/QtTest>

// ACF includes
#include <itest/CStandardTestExecutor.h>
#include <iimg/CGeneralBitmap.h>

// ImtCore includes
#include <imt2d/imt2d.h>


namespace
{


// A gray bitmap with the value f(x, y) in every pixel
template <class Function>
void CreateGrayBitmap(iimg::CGeneralBitmap& bitmap, int width, int height, Function function)
{
	QVERIFY(bitmap.CreateBitmap(iimg::IBitmap::PF_GRAY, istd::CIndex2d(width, height)));
	for (int y = 0; y < height; ++y){
		quint8* linePtr = static_cast<quint8*>(bitmap.GetLinePtr(y));
		for (int x = 0; x < width; ++x){
			linePtr[x] = quint8(function(x, y));
		}
	}
}


int GetGray(const QImage& tile, int x, int y)
{
	return tile.constScanLine(y)[x];
}


} // namespace


void CBitmapTileGeneratorTest::testLevels()
{
	iimg::CGeneralBitmap bitmap;
	CreateGrayBitmap(bitmap, 600, 300, [](int, int){ return 0; });

	imt2d::CBitmapTileGenerator generator(256);
	generator.SetBitmap(&bitmap);

	// 600 -> 300 -> 150: the last level fits into one tile
	QCOMPARE(generator.GetLevelCount(), 3);
	QCOMPARE(generator.GetLevelSize(1).GetX(), 300);
	QCOMPARE(generator.GetLevelSize(1).GetY(), 150);
	QCOMPARE(generator.GetColumnCount(0), 3);
	QCOMPARE(generator.GetRowCount(0), 2);
	QCOMPARE(generator.GetColumnCount(2), 1);

	// The tile at the right and bottom edge is smaller
	const QImage tile = generator.GetTile(0, 2, 1);
	QCOMPARE(tile.width(), 88);
	QCOMPARE(tile.height(), 44);
	QCOMPARE(tile.format(), QImage::Format_Grayscale8);

	QCOMPARE(imt2d::CBitmapTileGenerator::CalculateLevelCount(istd::CIndex2d(10000, 10000), 256), 7);
	QCOMPARE(imt2d::CBitmapTileGenerator::CalculateLevelCount(istd::CIndex2d(256, 100), 256), 1);
}


void CBitmapTileGeneratorTest::testGrayTilesAndReduction()
{
	iimg::CGeneralBitmap bitmap;
	CreateGrayBitmap(bitmap, 4, 4, [](int x, int y){ return 10 * (x + 4 * y); });

	imt2d::CBitmapTileGenerator generator(2);
	generator.SetBitmap(&bitmap);
	QCOMPARE(generator.GetLevelCount(), 2);

	const QImage tile = generator.GetTile(0, 1, 0);
	QCOMPARE(GetGray(tile, 0, 0), 20);
	QCOMPARE(GetGray(tile, 1, 1), 70);

	// A pixel of level 1 is the mean of 2 x 2 pixels of level 0
	const QImage reducedTile = generator.GetTile(1, 0, 0);
	QCOMPARE(reducedTile.width(), 2);
	QCOMPARE(GetGray(reducedTile, 0, 0), 25);
	QCOMPARE(GetGray(reducedTile, 1, 1), 125);
}


void CBitmapTileGeneratorTest::testReductionAtOddSize()
{
	iimg::CGeneralBitmap bitmap;
	CreateGrayBitmap(bitmap, 5, 3, [](int x, int){ return 50 * x; });

	imt2d::CBitmapTileGenerator generator(2);
	generator.SetBitmap(&bitmap);

	// 5 x 3 -> 3 x 2 -> 2 x 1
	QCOMPARE(generator.GetLevelCount(), 3);

	// The last column of level 1 comes from the last column of level 0 only
	const QImage tile = generator.GetTile(1, 1, 0);
	QCOMPARE(tile.width(), 1);
	QCOMPARE(tile.height(), 2);
	QCOMPARE(GetGray(tile, 0, 0), 200);
	QCOMPARE(GetGray(tile, 0, 1), 200);

	const QImage topTile = generator.GetTile(2, 0, 0);
	QCOMPARE(topTile.width(), 2);
	QCOMPARE(topTile.height(), 1);
}


void CBitmapTileGeneratorTest::testWindow()
{
	iimg::CGeneralBitmap bitmap;
	QVERIFY(bitmap.CreateBitmap(iimg::IBitmap::PF_GRAY16, istd::CIndex2d(3, 1)));
	quint16* linePtr = static_cast<quint16*>(bitmap.GetLinePtr(0));
	linePtr[0] = 0;
	linePtr[1] = 500;
	linePtr[2] = 65535;

	imt2d::CBitmapTileGenerator generator;
	generator.SetBitmap(&bitmap);

	// Without a window: the full range of 16 bits
	QImage tile = generator.GetTile(0, 0, 0);
	QCOMPARE(GetGray(tile, 0, 0), 0);
	QCOMPARE(GetGray(tile, 1, 0), 2);
	QCOMPARE(GetGray(tile, 2, 0), 255);

	generator.SetWindow(0, 2000);
	tile = generator.GetTile(0, 0, 0);
	QCOMPARE(GetGray(tile, 1, 0), 64);
	QCOMPARE(GetGray(tile, 2, 0), 255);
}


void CBitmapTileGeneratorTest::testColor()
{
	iimg::CGeneralBitmap bitmap;
	QVERIFY(bitmap.CreateBitmap(iimg::IBitmap::PF_RGB, istd::CIndex2d(1, 1)));
	static_cast<quint32*>(bitmap.GetLinePtr(0))[0] = 0x00112233u;

	imt2d::CBitmapTileGenerator generator;
	generator.SetBitmap(&bitmap);

	QImage tile = generator.GetTile(0, 0, 0);
	QCOMPARE(tile.format(), QImage::Format_ARGB32);
	QCOMPARE(tile.pixel(0, 0), qRgba(0x11, 0x22, 0x33, 0xff));

	iimg::CGeneralBitmap bitmap24;
	QVERIFY(bitmap24.CreateBitmap(iimg::IBitmap::PF_RGB24, istd::CIndex2d(1, 1)));
	quint8* pixelPtr = static_cast<quint8*>(bitmap24.GetLinePtr(0));
	pixelPtr[0] = 0x44;
	pixelPtr[1] = 0x55;
	pixelPtr[2] = 0x66;

	generator.SetBitmap(&bitmap24);
	tile = generator.GetTile(0, 0, 0);
	QCOMPARE(tile.pixel(0, 0), qRgb(0x44, 0x55, 0x66));
}


void CBitmapTileGeneratorTest::testInvalidTiles()
{
	imt2d::CBitmapTileGenerator generator;
	QVERIFY(generator.GetTile(0, 0, 0).isNull());
	QCOMPARE(generator.GetLevelCount(), 0);

	iimg::CGeneralBitmap bitmap;
	CreateGrayBitmap(bitmap, 10, 10, [](int, int){ return 1; });
	generator.SetBitmap(&bitmap);

	QVERIFY(!generator.GetTile(0, 0, 0).isNull());
	QVERIFY(generator.GetTile(0, 1, 0).isNull());
	QVERIFY(generator.GetTile(1, 0, 0).isNull());
	QVERIFY(generator.GetTile(-1, 0, 0).isNull());
}


void CBitmapTileGeneratorTest::testParseTileRequest()
{
	imt2d::CBitmapTileService::TileRequest request;
	QVERIFY(imt2d::CBitmapTileService::ParseTileRequest(QStringLiteral("img/2/3/4?window=10,200"), request));
	QCOMPARE(request.imageId, QByteArray("img"));
	QCOMPARE(request.level, 2);
	QCOMPARE(request.column, 3);
	QCOMPARE(request.row, 4);
	QCOMPARE(request.lowerValue, 10.0);
	QCOMPARE(request.upperValue, 200.0);

	QVERIFY(imt2d::CBitmapTileService::ParseTileRequest(QStringLiteral("a/b/1/2/3"), request));
	QCOMPARE(request.imageId, QByteArray("a/b"));
	QCOMPARE(request.lowerValue, 0.0);
	QCOMPARE(request.upperValue, 0.0);

	// An empty window: the full range
	QVERIFY(imt2d::CBitmapTileService::ParseTileRequest(QStringLiteral("img/0/0/0?window="), request));
	QCOMPARE(request.upperValue, 0.0);

	QVERIFY(!imt2d::CBitmapTileService::ParseTileRequest(QStringLiteral("img/x/1/2"), request));
	QVERIFY(!imt2d::CBitmapTileService::ParseTileRequest(QStringLiteral("img/1/2"), request));
}


void CBitmapTileGeneratorTest::testServiceTiles()
{
	iimg::CGeneralBitmap bitmap;
	CreateGrayBitmap(bitmap, 600, 300, [](int x, int){ return x % 256; });

	imt2d::CBitmapTileService service;
	service.RegisterBitmap("img", &bitmap);
	QVERIFY(service.IsRegistered("img"));

	const QImage tile = service.GetTile(QStringLiteral("img/0/2/1"));
	QCOMPARE(tile.width(), 88);
	QCOMPARE(tile.height(), 44);

	// The window of the request is applied
	const QImage windowTile = service.GetTile(QStringLiteral("img/0/0/0?window=0,100"));
	QCOMPARE(GetGray(windowTile, 50, 0), 128);
	QCOMPARE(GetGray(windowTile, 200, 0), 255);

	QVERIFY(service.GetTile(QStringLiteral("other/0/0/0")).isNull());

	service.UnregisterBitmap("img");
	QVERIFY(service.GetTile(QStringLiteral("img/0/0/0")).isNull());
}


void CBitmapTileGeneratorTest::testServiceFillsSdlSource()
{
	iimg::CGeneralBitmap bitmap;
	CreateGrayBitmap(bitmap, 600, 300, [](int, int){ return 0; });

	imt2d::CBitmapTileService service;
	service.RegisterBitmap("img", &bitmap);

	sdl::V1_0::imt2d::CTiledImageSource sdlSource;
	QVERIFY(service.FillSdlSource("img", QStringLiteral("image://tiles/{imageId}/{level}/{x}/{y}?window={window}"), QStringLiteral("0,1000"), sdlSource));
	QCOMPARE(*sdlSource.imageId, QByteArray("img"));
	QCOMPARE(*sdlSource.imageSize->x, 600.0);
	QCOMPARE(*sdlSource.imageSize->y, 300.0);
	QCOMPARE(*sdlSource.tileSize, 256);
	QCOMPARE(*sdlSource.levelCount, 3);
	QCOMPARE(*sdlSource.window, QStringLiteral("0,1000"));

	QVERIFY(!service.FillSdlSource("other", QString(), QString(), sdlSource));
}


I_ADD_TEST(CBitmapTileGeneratorTest);


