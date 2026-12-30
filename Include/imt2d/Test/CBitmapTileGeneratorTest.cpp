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


// Lookup table: gray value g (0..1) gives the color (g, 1 - g, 0.5); with isRgb false a single value (no color)
class CTestLookupTable: virtual public icmm::IColorTransformation
{
public:
	explicit CTestLookupTable(bool isRgb = true)
	:	m_isRgb(isRgb)
	{
	}

	// reimplemented (icmm::IColorTransformation)
	virtual bool GetValueAt(const icmm::CVarColor& argument, icmm::CVarColor& result) const override
	{
		const double gray = argument.GetElement(0);
		if (!m_isRgb){
			result = icmm::CVarColor(1, gray);

			return true;
		}

		result = icmm::CVarColor(3);
		result.SetElement(0, gray);
		result.SetElement(1, 1.0 - gray);
		result.SetElement(2, 0.5);

		return true;
	}

	virtual icmm::CVarColor GetValueAt(const icmm::CVarColor& argument) const override
	{
		icmm::CVarColor result;
		GetValueAt(argument, result);

		return result;
	}

private:
	bool m_isRgb;
};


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

	// RGBA keeps the alpha
	iimg::CGeneralBitmap bitmapRgba;
	QVERIFY(bitmapRgba.CreateBitmap(iimg::IBitmap::PF_RGBA, istd::CIndex2d(1, 1)));
	static_cast<quint32*>(bitmapRgba.GetLinePtr(0))[0] = 0x80445566u;

	generator.SetBitmap(&bitmapRgba);
	tile = generator.GetTile(0, 0, 0);
	QCOMPARE(tile.pixel(0, 0), qRgba(0x44, 0x55, 0x66, 0x80));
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


void CBitmapTileGeneratorTest::testLookupTable()
{
	iimg::CGeneralBitmap bitmap;
	CreateGrayBitmap(bitmap, 300, 10, [](int x, int){ return x % 256; });

	imt2d::CBitmapTileGenerator generator;
	generator.SetBitmap(&bitmap);
	QCOMPARE(generator.GetTile(0, 0, 0).format(), QImage::Format_Grayscale8);

	// As iview::CImageShape::SetLookupTableToImage: the gray value is the index of the color table
	CTestLookupTable lookupTable;
	generator.SetColorTransformation(&lookupTable);
	QCOMPARE(generator.GetColorTable().size(), 256);

	const QImage tile = generator.GetTile(0, 0, 0);
	QCOMPARE(tile.format(), QImage::Format_Indexed8);
	QCOMPARE(tile.pixelIndex(10, 0), 10);
	QCOMPARE(tile.pixel(0, 0), qRgb(0, 255, 127));
	QCOMPARE(tile.pixel(255, 3), qRgb(255, 0, 127));

	// The reduced levels are computed from the gray values: the mean of 0, 1, 0, 1 is 1
	const QImage reducedTile = generator.GetTile(1, 0, 0);
	QCOMPARE(reducedTile.format(), QImage::Format_Indexed8);
	QCOMPARE(reducedTile.pixelIndex(0, 0), 1);

	// The window is applied before the lookup table
	generator.SetWindow(0.0, 100.0);
	QCOMPARE(generator.GetTile(0, 0, 0).pixel(200, 0), qRgb(255, 0, 127));
	QCOMPARE(generator.GetTile(0, 0, 0).pixelIndex(50, 0), 128);
	generator.SetWindow(0.0, 0.0);

	// A result without three elements keeps the gray value
	CTestLookupTable grayLookupTable(false);
	generator.SetColorTransformation(&grayLookupTable);
	QCOMPARE(generator.GetTile(0, 0, 0).pixel(10, 0), qRgb(10, 10, 10));

	generator.SetColorTransformation(nullptr);
	QVERIFY(generator.GetColorTable().isEmpty());
	QCOMPARE(generator.GetTile(0, 0, 0).format(), QImage::Format_Grayscale8);

	// Color bitmaps are not changed
	iimg::CGeneralBitmap colorBitmap;
	QVERIFY(colorBitmap.CreateBitmap(iimg::IBitmap::PF_RGBA, istd::CIndex2d(4, 4)));
	generator.SetBitmap(&colorBitmap);
	generator.SetColorTransformation(&lookupTable);
	QCOMPARE(generator.GetTile(0, 0, 0).format(), QImage::Format_ARGB32);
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
	QVERIFY(request.lutId.isEmpty());

	QVERIFY(imt2d::CBitmapTileService::ParseTileRequest(QStringLiteral("img/2/3/4?window=10,200&lut=heat"), request));
	QCOMPARE(request.upperValue, 200.0);
	QCOMPARE(request.lutId, QByteArray("heat"));

	QVERIFY(imt2d::CBitmapTileService::ParseTileRequest(QStringLiteral("a/b/1/2/3"), request));
	QCOMPARE(request.imageId, QByteArray("a/b"));
	QCOMPARE(request.lowerValue, 0.0);
	QCOMPARE(request.upperValue, 0.0);
	QVERIFY(request.lutId.isEmpty());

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
	QVERIFY(!sdlSource.lut);

	sdl::V1_0::imt2d::CTiledImageSource lutSource;
	QVERIFY(service.FillSdlSource("img", QString(), QString(), lutSource, "heat"));
	QCOMPARE(*lutSource.lut, QByteArray("heat"));
	QVERIFY(!lutSource.window);

	QVERIFY(!service.FillSdlSource("other", QString(), QString(), sdlSource));
}


void CBitmapTileGeneratorTest::testServiceTileRequest()
{
	iimg::CGeneralBitmap bitmap;
	CreateGrayBitmap(bitmap, 600, 300, [](int x, int){ return x % 256; });

	imt2d::CBitmapTileService service;
	service.RegisterBitmap("img", &bitmap);

	imt2d::CBitmapTileService::TileRequest request;
	request.imageId = "img";
	request.level = 1;
	request.column = 1;
	request.row = 0;
	const QImage tile = service.GetTile(request);
	QCOMPARE(tile.width(), 44);
	QCOMPARE(tile.height(), 150);

	request.level = 3;
	QVERIFY(service.GetTile(request).isNull());

	request.level = 0;
	request.column = 0;
	request.lowerValue = 0.0;
	request.upperValue = 100.0;
	QCOMPARE(GetGray(service.GetTile(request), 50, 0), 128);
}


void CBitmapTileGeneratorTest::testServiceLookupTable()
{
	iimg::CGeneralBitmap bitmap;
	CreateGrayBitmap(bitmap, 600, 300, [](int x, int){ return x % 256; });

	imt2d::CBitmapTileService service;
	service.RegisterBitmap("img", &bitmap);

	CTestLookupTable lookupTable;
	service.RegisterLookupTable("heat", lookupTable);
	QVERIFY(service.HasLookupTable("heat"));
	QCOMPARE(service.GetLookupTableIds(), QByteArrayList() << "heat");

	const QImage lutTile = service.GetTile(QStringLiteral("img/0/0/0?lut=heat"));
	QCOMPARE(lutTile.format(), QImage::Format_Indexed8);
	QCOMPARE(lutTile.pixel(255, 0), qRgb(255, 0, 127));

	// Window and lookup table together; the gray tile again without the lookup table
	QCOMPARE(service.GetTile(QStringLiteral("img/0/0/0?window=0,100&lut=heat")).pixel(200, 0), qRgb(255, 0, 127));
	QCOMPARE(service.GetTile(QStringLiteral("img/0/0/0")).format(), QImage::Format_Grayscale8);

	// An unknown lookup table gives no tile
	QVERIFY(service.GetTile(QStringLiteral("img/0/0/0?lut=other")).isNull());

	imt2d::CBitmapTileService::TileRequest request;
	request.imageId = "img";
	request.lutId = "heat";
	QCOMPARE(service.GetTile(request).pixel(0, 0), qRgb(0, 255, 127));

	service.UnregisterLookupTable("heat");
	QVERIFY(!service.HasLookupTable("heat"));
	QVERIFY(service.GetTile(request).isNull());
}


void CBitmapTileGeneratorTest::testParseWindow()
{
	double lowerValue = -1.0;
	double upperValue = -1.0;
	QVERIFY(imt2d::CBitmapTileService::ParseWindow(QString(), lowerValue, upperValue));
	QCOMPARE(lowerValue, 0.0);
	QCOMPARE(upperValue, 0.0);

	QVERIFY(imt2d::CBitmapTileService::ParseWindow(QStringLiteral("100, 4000.5"), lowerValue, upperValue));
	QCOMPARE(lowerValue, 100.0);
	QCOMPARE(upperValue, 4000.5);

	QVERIFY(!imt2d::CBitmapTileService::ParseWindow(QStringLiteral("100"), lowerValue, upperValue));
	QCOMPARE(lowerValue, 0.0);
	QCOMPARE(upperValue, 0.0);
	QVERIFY(!imt2d::CBitmapTileService::ParseWindow(QStringLiteral("a,b"), lowerValue, upperValue));
}


void CBitmapTileGeneratorTest::testEncodeTile()
{
	QImage tile(20, 10, QImage::Format_Grayscale8);
	tile.fill(77);

	const QByteArray png = imt2d::CBitmapTileService::EncodeTile(tile, sdl::V1_0::imt2d::ImageFormat::PNG);
	QVERIFY(png.startsWith("\x89PNG"));
	const QImage decodedPng = QImage::fromData(png, "PNG");
	QCOMPARE(decodedPng.size(), tile.size());
	QCOMPARE(qGray(decodedPng.pixel(5, 5)), 77);

	// SVG cannot hold a tile: PNG
	QVERIFY(imt2d::CBitmapTileService::EncodeTile(tile, sdl::V1_0::imt2d::ImageFormat::SVG).startsWith("\x89PNG"));

	QVERIFY(imt2d::CBitmapTileService::EncodeTile(QImage(), sdl::V1_0::imt2d::ImageFormat::PNG).isEmpty());
}


I_ADD_TEST(CBitmapTileGeneratorTest);


