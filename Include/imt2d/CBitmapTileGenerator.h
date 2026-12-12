// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

// Qt includes
#include <QtCore/QHash>
#include <QtCore/QList>
#include <QtCore/QVector>
#include <QtGui/QImage>

// ACF includes
#include <istd/CIndex2d.h>
#include <iimg/IBitmap.h>
#include <icmm/IColorTransformation.h>


namespace imt2d
{

/**
	Tiles of a bitmap as a pyramid for the display of large images (SDL TiledImageSource, QML TiledImageShape).
	Level 0 is the original resolution, every further level is half as large (a pixel is the mean of 2 x 2 pixels of
	the level below); the last level fits into one tile. Tiles at the right and bottom edge are smaller.
	Gray values of more than 8 bits and floating point values are mapped to 8 bits by the window; color bitmaps are
	taken as they are. Gray tiles can be colored by a lookup table (icmm::IColorTransformation of the gray value 0..1,
	as iview::CImageShape::SetLookupTableToImage). Tiles are created on demand; the most recently used ones are kept.
*/
class CBitmapTileGenerator
{
public:
	static constexpr int DefaultTileSize		= 256;
	static constexpr int DefaultMaxCachedTiles	= 512;

	explicit CBitmapTileGenerator(int tileSize = DefaultTileSize);

	/**
		Sets the bitmap (not owned, it must live as long as it is set) and clears the created tiles.
	*/
	void SetBitmap(const iimg::IBitmap* bitmapPtr);
	const iimg::IBitmap* GetBitmap() const;

	/**
		Sets the window for gray values: lowerValue is shown black, upperValue white.
		If lowerValue >= upperValue, the full range of the pixel format is used (floating point: 0..1).
		Clears the created tiles.
	*/
	void SetWindow(double lowerValue, double upperValue);

	/**
		Sets the lookup table applied to gray tiles after the window, as iview::CImageShape::SetLookupTableToImage:
		the transformation gets the gray value 0..1, a result with three elements is the RGB color (0..1), any other
		result keeps the gray value. The transformation is evaluated here, it is not kept. Null: no lookup table.
		The created tiles stay valid: the lookup table is applied when a tile is returned.
	*/
	void SetColorTransformation(const icmm::IColorTransformation* colorTransformationPtr);
	/**
		Sets the color table of the lookup table directly (256 entries, see CreateColorTable); empty: no lookup table.
	*/
	void SetColorTable(const QVector<QRgb>& colorTable);
	/**
		The color table of the lookup table (256 entries); empty without a lookup table.
	*/
	const QVector<QRgb>& GetColorTable() const;

	void SetMaxCachedTiles(int maxCachedTiles);

	int GetTileSize() const;
	istd::CIndex2d GetImageSize() const;
	int GetLevelCount() const;
	istd::CIndex2d GetLevelSize(int level) const;
	int GetColumnCount(int level) const;
	int GetRowCount(int level) const;

	/**
		The tile of the level at the column and row: QImage::Format_Grayscale8 for gray bitmaps
		(QImage::Format_Indexed8 with the color table of the lookup table), QImage::Format_ARGB32 for color bitmaps. A null image if the bitmap is missing, its pixel format is not supported or the tile does not exist.
	*/
	QImage GetTile(int level, int column, int row) const;

	static bool IsPixelFormatSupported(iimg::IBitmap::PixelFormat pixelFormat);
	static int CalculateLevelCount(const istd::CIndex2d& imageSize, int tileSize);

	/**
		The color table for the gray values 0..255 as iview::CImageShape::SetLookupTableToImage creates it.
	*/
	static QVector<QRgb> CreateColorTable(const icmm::IColorTransformation& colorTransformation);

private:
	/**
		The tile without the lookup table; created tiles are kept.
	*/
	QImage GetBaseTile(int level, int column, int row) const;
	QImage CreateTile(int level, int column, int row) const;
	QImage CreateBaseTile(int column, int row) const;
	QImage CreateReducedTile(int level, int column, int row) const;
	bool IsGrayFormat() const;
	quint8 ToGray(double value, double lowerDefault, double upperDefault) const;
	void AddToCache(quint64 key, const QImage& tile) const;

	static quint64 GetTileKey(int level, int column, int row);

	int m_tileSize;
	int m_maxCachedTiles;
	const iimg::IBitmap* m_bitmapPtr;
	double m_lowerValue;
	double m_upperValue;
	QVector<QRgb> m_colorTable;

	mutable QHash<quint64, QImage> m_tileCache;
	mutable QList<quint64> m_cacheOrder; // least recently used first
};


} // namespace imt2d


