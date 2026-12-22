// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imt2d/CBitmapTileGenerator.h>

// STL includes
#include <algorithm>
#include <limits>


namespace imt2d
{


namespace
{


int ToColorValue(double value)
{
	return qBound(0, int(value * 255), 255);
}


} // namespace


// public methods

CBitmapTileGenerator::CBitmapTileGenerator(int tileSize)
:	m_tileSize(std::max(1, tileSize)),
	m_maxCachedTiles(DefaultMaxCachedTiles),
	m_bitmapPtr(nullptr),
	m_lowerValue(0.0),
	m_upperValue(0.0)
{
}


void CBitmapTileGenerator::SetBitmap(const iimg::IBitmap* bitmapPtr)
{
	m_bitmapPtr = bitmapPtr;

	m_tileCache.clear();
	m_cacheOrder.clear();
}


const iimg::IBitmap* CBitmapTileGenerator::GetBitmap() const
{
	return m_bitmapPtr;
}


void CBitmapTileGenerator::SetWindow(double lowerValue, double upperValue)
{
	m_lowerValue = lowerValue;
	m_upperValue = upperValue;

	m_tileCache.clear();
	m_cacheOrder.clear();
}


void CBitmapTileGenerator::SetColorTransformation(const icmm::IColorTransformation* colorTransformationPtr)
{
	if (colorTransformationPtr != nullptr){
		m_colorTable = CreateColorTable(*colorTransformationPtr);
	}
	else{
		m_colorTable.clear();
	}
}


void CBitmapTileGenerator::SetColorTable(const QVector<QRgb>& colorTable)
{
	if (colorTable.isEmpty() || colorTable.size() == 256){
		m_colorTable = colorTable;
	}
}


const QVector<QRgb>& CBitmapTileGenerator::GetColorTable() const
{
	return m_colorTable;
}


void CBitmapTileGenerator::SetMaxCachedTiles(int maxCachedTiles)
{
	m_maxCachedTiles = std::max(0, maxCachedTiles);

	while (m_cacheOrder.size() > m_maxCachedTiles){
		m_tileCache.remove(m_cacheOrder.takeFirst());
	}
}


int CBitmapTileGenerator::GetTileSize() const
{
	return m_tileSize;
}


istd::CIndex2d CBitmapTileGenerator::GetImageSize() const
{
	if (m_bitmapPtr == nullptr){
		return istd::CIndex2d(0, 0);
	}

	return m_bitmapPtr->GetImageSize();
}


int CBitmapTileGenerator::GetLevelCount() const
{
	return CalculateLevelCount(GetImageSize(), m_tileSize);
}


istd::CIndex2d CBitmapTileGenerator::GetLevelSize(int level) const
{
	istd::CIndex2d size = GetImageSize();
	for (int levelIndex = 0; levelIndex < level; ++levelIndex){
		size = istd::CIndex2d((size.GetX() + 1) / 2, (size.GetY() + 1) / 2);
	}

	return size;
}


int CBitmapTileGenerator::GetColumnCount(int level) const
{
	return (GetLevelSize(level).GetX() + m_tileSize - 1) / m_tileSize;
}


int CBitmapTileGenerator::GetRowCount(int level) const
{
	return (GetLevelSize(level).GetY() + m_tileSize - 1) / m_tileSize;
}


QImage CBitmapTileGenerator::GetTile(int level, int column, int row) const
{
	QImage tile = GetBaseTile(level, column, row);
	if (m_colorTable.isEmpty() || tile.format() != QImage::Format_Grayscale8){
		return tile;
	}

	// The gray values are the indices of the color table: the pixels stay, only the format changes
	tile.reinterpretAsFormat(QImage::Format_Indexed8);
	tile.setColorTable(m_colorTable);

	return tile;
}


bool CBitmapTileGenerator::IsPixelFormatSupported(iimg::IBitmap::PixelFormat pixelFormat)
{
	switch (pixelFormat){
	case iimg::IBitmap::PF_GRAY:
	case iimg::IBitmap::PF_GRAY16:
	case iimg::IBitmap::PF_GRAY32:
	case iimg::IBitmap::PF_FLOAT32:
	case iimg::IBitmap::PF_FLOAT64:
	case iimg::IBitmap::PF_RGB:
	case iimg::IBitmap::PF_RGBA:
	case iimg::IBitmap::PF_RGB24:
		return true;
	default:
		return false;
	}
}


int CBitmapTileGenerator::CalculateLevelCount(const istd::CIndex2d& imageSize, int tileSize)
{
	int size = std::max(imageSize.GetX(), imageSize.GetY());
	if (size <= 0 || tileSize <= 0){
		return 0;
	}

	int levelCount = 1;
	while (size > tileSize){
		size = (size + 1) / 2;
		++levelCount;
	}

	return levelCount;
}


QVector<QRgb> CBitmapTileGenerator::CreateColorTable(const icmm::IColorTransformation& colorTransformation)
{
	QVector<QRgb> colorTable;
	colorTable.reserve(256);

	for (int colorIndex = 0; colorIndex < 256; ++colorIndex){
		icmm::CVarColor argumentColor;
		argumentColor.SetElementsCount(1);
		argumentColor.SetElement(0, colorIndex / 255.0);

		const icmm::CVarColor result = colorTransformation.GetValueAt(argumentColor);
		if (result.GetElementsCount() == 3){
			colorTable.append(qRgb(ToColorValue(result[0]), ToColorValue(result[1]), ToColorValue(result[2])));
		}
		else{
			colorTable.append(qRgb(colorIndex, colorIndex, colorIndex));
		}
	}

	return colorTable;
}


// private methods

QImage CBitmapTileGenerator::GetBaseTile(int level, int column, int row) const
{
	if (		m_bitmapPtr == nullptr ||
				!IsPixelFormatSupported(m_bitmapPtr->GetPixelFormat()) ||
				level < 0 ||
				level >= GetLevelCount() ||
				column < 0 ||
				row < 0 ||
				column >= GetColumnCount(level) ||
				row >= GetRowCount(level)){
		return QImage();
	}

	const quint64 key = GetTileKey(level, column, row);
	if (m_tileCache.contains(key)){
		m_cacheOrder.removeOne(key);
		m_cacheOrder.append(key);

		return m_tileCache.value(key);
	}

	QImage tile = CreateTile(level, column, row);
	AddToCache(key, tile);

	return tile;
}


QImage CBitmapTileGenerator::CreateTile(int level, int column, int row) const
{
	if (level == 0){
		return CreateBaseTile(column, row);
	}

	return CreateReducedTile(level, column, row);
}


QImage CBitmapTileGenerator::CreateBaseTile(int column, int row) const
{
	const istd::CIndex2d imageSize = GetImageSize();
	const int left = column * m_tileSize;
	const int top = row * m_tileSize;
	const int width = std::min(m_tileSize, imageSize.GetX() - left);
	const int height = std::min(m_tileSize, imageSize.GetY() - top);

	const iimg::IBitmap::PixelFormat pixelFormat = m_bitmapPtr->GetPixelFormat();
	QImage tile(width, height, IsGrayFormat() ? QImage::Format_Grayscale8 : QImage::Format_ARGB32);

	for (int y = 0; y < height; ++y){
		const void* sourceLinePtr = m_bitmapPtr->GetLinePtr(top + y);
		uchar* targetLinePtr = tile.scanLine(y);

		for (int x = 0; x < width; ++x){
			const int sourceX = left + x;

			switch (pixelFormat){
			case iimg::IBitmap::PF_GRAY:{
				const quint8 value = static_cast<const quint8*>(sourceLinePtr)[sourceX];
				targetLinePtr[x] = (m_lowerValue < m_upperValue) ? ToGray(value, 0.0, 255.0) : value;
				break;
			}
			case iimg::IBitmap::PF_GRAY16:
				targetLinePtr[x] = ToGray(static_cast<const quint16*>(sourceLinePtr)[sourceX], 0.0, std::numeric_limits<quint16>::max());
				break;
			case iimg::IBitmap::PF_GRAY32:
				targetLinePtr[x] = ToGray(static_cast<const quint32*>(sourceLinePtr)[sourceX], 0.0, std::numeric_limits<quint32>::max());
				break;
			case iimg::IBitmap::PF_FLOAT32:
				targetLinePtr[x] = ToGray(static_cast<const float*>(sourceLinePtr)[sourceX], 0.0, 1.0);
				break;
			case iimg::IBitmap::PF_FLOAT64:
				targetLinePtr[x] = ToGray(static_cast<const double*>(sourceLinePtr)[sourceX], 0.0, 1.0);
				break;
			case iimg::IBitmap::PF_RGB:
				reinterpret_cast<quint32*>(targetLinePtr)[x] = static_cast<const quint32*>(sourceLinePtr)[sourceX] | 0xff000000u;
				break;
			case iimg::IBitmap::PF_RGBA:
				reinterpret_cast<quint32*>(targetLinePtr)[x] = static_cast<const quint32*>(sourceLinePtr)[sourceX];
				break;
			case iimg::IBitmap::PF_RGB24:{
				const quint8* pixelPtr = static_cast<const quint8*>(sourceLinePtr) + sourceX * 3;
				reinterpret_cast<quint32*>(targetLinePtr)[x] = qRgb(pixelPtr[0], pixelPtr[1], pixelPtr[2]);
				break;
			}
			default:
				break;
			}
		}
	}

	return tile;
}


QImage CBitmapTileGenerator::CreateReducedTile(int level, int column, int row) const
{
	const istd::CIndex2d levelSize = GetLevelSize(level);
	const istd::CIndex2d lowerLevelSize = GetLevelSize(level - 1);
	const int width = std::min(m_tileSize, levelSize.GetX() - column * m_tileSize);
	const int height = std::min(m_tileSize, levelSize.GetY() - row * m_tileSize);
	const bool isGray = IsGrayFormat();
	const int channelCount = isGray ? 1 : 4;

	// The up to 2 x 2 tiles of the level below that this tile covers
	QImage lowerTiles[2][2];
	for (int dy = 0; dy < 2; ++dy){
		for (int dx = 0; dx < 2; ++dx){
			lowerTiles[dy][dx] = GetBaseTile(level - 1, column * 2 + dx, row * 2 + dy);
		}
	}

	QImage tile(width, height, isGray ? QImage::Format_Grayscale8 : QImage::Format_ARGB32);

	for (int y = 0; y < height; ++y){
		uchar* targetLinePtr = tile.scanLine(y);

		for (int x = 0; x < width; ++x){
			int sums[4] = {0, 0, 0, 0};
			int count = 0;

			// The 2 x 2 pixels of the level below, without those outside the image
			for (int sy = 0; sy < 2; ++sy){
				const int lowerY = (row * m_tileSize + y) * 2 + sy;
				if (lowerY >= lowerLevelSize.GetY()){
					continue;
				}

				for (int sx = 0; sx < 2; ++sx){
					const int lowerX = (column * m_tileSize + x) * 2 + sx;
					if (lowerX >= lowerLevelSize.GetX()){
						continue;
					}

					const int lowerColumn = lowerX / m_tileSize;
					const int lowerRow = lowerY / m_tileSize;
					const QImage& lowerTile = lowerTiles[lowerRow - row * 2][lowerColumn - column * 2];
					const uchar* pixelPtr = lowerTile.constScanLine(lowerY - lowerRow * m_tileSize) + (lowerX - lowerColumn * m_tileSize) * channelCount;
					for (int channel = 0; channel < channelCount; ++channel){
						sums[channel] += pixelPtr[channel];
					}
					++count;
				}
			}

			uchar* targetPixelPtr = targetLinePtr + x * channelCount;
			for (int channel = 0; channel < channelCount; ++channel){
				targetPixelPtr[channel] = static_cast<uchar>((sums[channel] + count / 2) / std::max(count, 1));
			}
		}
	}

	return tile;
}


bool CBitmapTileGenerator::IsGrayFormat() const
{
	switch (m_bitmapPtr->GetPixelFormat()){
	case iimg::IBitmap::PF_RGB:
	case iimg::IBitmap::PF_RGBA:
	case iimg::IBitmap::PF_RGB24:
		return false;
	default:
		return true;
	}
}


quint8 CBitmapTileGenerator::ToGray(double value, double lowerDefault, double upperDefault) const
{
	double lowerValue = lowerDefault;
	double upperValue = upperDefault;
	if (m_lowerValue < m_upperValue){
		lowerValue = m_lowerValue;
		upperValue = m_upperValue;
	}

	const double gray = 255.0 * (value - lowerValue) / (upperValue - lowerValue);
	if (!(gray > 0.0)){
		return 0;
	}
	if (gray >= 255.0){
		return 255;
	}

	return static_cast<quint8>(gray + 0.5);
}


void CBitmapTileGenerator::AddToCache(quint64 key, const QImage& tile) const
{
	if (m_maxCachedTiles <= 0){
		return;
	}

	while (m_cacheOrder.size() >= m_maxCachedTiles){
		m_tileCache.remove(m_cacheOrder.takeFirst());
	}

	m_tileCache.insert(key, tile);
	m_cacheOrder.append(key);
}


quint64 CBitmapTileGenerator::GetTileKey(int level, int column, int row)
{
	return (quint64(quint32(level)) << 48) | (quint64(quint32(column) & 0xffffffu) << 24) | quint64(quint32(row) & 0xffffffu);
}


} // namespace imt2d


