// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imt2d/CBitmapTileService.h>

// Qt includes
#include <QtCore/QBuffer>
#include <QtCore/QMutexLocker>
#include <QtCore/QStringList>
#include <QtCore/QUrlQuery>


namespace imt2d
{


// public methods

CBitmapTileService::CBitmapTileService(int tileSize)
:	m_tileSize(tileSize)
{
}


void CBitmapTileService::RegisterBitmap(const QByteArray& imageId, const iimg::IBitmap* bitmapPtr)
{
	ImageInfo info;
	info.generatorPtr = std::make_shared<CBitmapTileGenerator>(m_tileSize);
	info.generatorPtr->SetBitmap(bitmapPtr);

	QMutexLocker locker(&m_mutex);
	m_images.insert(imageId, info);
}


void CBitmapTileService::UnregisterBitmap(const QByteArray& imageId)
{
	QMutexLocker locker(&m_mutex);
	m_images.remove(imageId);
}


bool CBitmapTileService::IsRegistered(const QByteArray& imageId) const
{
	QMutexLocker locker(&m_mutex);

	return m_images.contains(imageId);
}


void CBitmapTileService::RegisterLookupTable(const QByteArray& lutId, const icmm::IColorTransformation& colorTransformation)
{
	const QVector<QRgb> colorTable = CBitmapTileGenerator::CreateColorTable(colorTransformation);

	QMutexLocker locker(&m_mutex);
	m_lookupTables.insert(lutId, colorTable);

	// The images that show this lookup table get the new colors
	for (ImageInfo& info : m_images){
		if (!lutId.isEmpty() && info.lutId == lutId){
			info.generatorPtr->SetColorTable(colorTable);
		}
	}
}


void CBitmapTileService::UnregisterLookupTable(const QByteArray& lutId)
{
	QMutexLocker locker(&m_mutex);
	m_lookupTables.remove(lutId);
}


bool CBitmapTileService::HasLookupTable(const QByteArray& lutId) const
{
	QMutexLocker locker(&m_mutex);

	return m_lookupTables.contains(lutId);
}


QByteArrayList CBitmapTileService::GetLookupTableIds() const
{
	QMutexLocker locker(&m_mutex);

	return m_lookupTables.keys();
}


QImage CBitmapTileService::GetTile(const QString& tileRequest) const
{
	TileRequest request;
	if (!ParseTileRequest(tileRequest, request)){
		return QImage();
	}

	return GetTile(request);
}


QImage CBitmapTileService::GetTile(const TileRequest& request) const
{
	QMutexLocker locker(&m_mutex);

	auto imageIter = m_images.find(request.imageId);
	if (imageIter == m_images.end()){
		return QImage();
	}

	// An unknown lookup table: no tile instead of a tile without the lookup table
	const bool hasLookupTable = !request.lutId.isEmpty();
	auto lookupTableIter = m_lookupTables.constFind(request.lutId);
	if (hasLookupTable && lookupTableIter == m_lookupTables.constEnd()){
		return QImage();
	}

	// A changed window: the tiles are created again
	ImageInfo& info = imageIter.value();
	if (info.lowerValue != request.lowerValue || info.upperValue != request.upperValue){
		info.lowerValue = request.lowerValue;
		info.upperValue = request.upperValue;
		info.generatorPtr->SetWindow(request.lowerValue, request.upperValue);
	}

	// A changed lookup table: only the color table of the returned tiles changes
	if (info.lutId != request.lutId){
		info.lutId = request.lutId;
		info.generatorPtr->SetColorTable(hasLookupTable ? lookupTableIter.value() : QVector<QRgb>());
	}

	return info.generatorPtr->GetTile(request.level, request.column, request.row);
}


bool CBitmapTileService::FillSdlSource(
			const QByteArray& imageId,
			const QString& urlTemplate,
			const QString& window,
			sdl::V1_0::imt2d::CTiledImageSource& sdlSource,
			const QByteArray& lutId) const
{
	QMutexLocker locker(&m_mutex);

	auto imageIter = m_images.constFind(imageId);
	if (imageIter == m_images.constEnd()){
		return false;
	}

	const CBitmapTileGenerator& generator = *imageIter.value().generatorPtr;
	const istd::CIndex2d imageSize = generator.GetImageSize();

	sdlSource.imageId = imageId;
	sdl::V1_0::imt2d::CPoint2d& sdlSize = sdlSource.imageSize.emplace();
	sdlSize.x = double(imageSize.GetX());
	sdlSize.y = double(imageSize.GetY());
	sdlSource.tileSize = generator.GetTileSize();
	sdlSource.levelCount = generator.GetLevelCount();
	sdlSource.urlTemplate = urlTemplate;
	if (!window.isEmpty()){
		sdlSource.window = window;
	}
	if (!lutId.isEmpty()){
		sdlSource.lut = lutId;
	}

	return true;
}


bool CBitmapTileService::ParseTileRequest(const QString& tileRequest, TileRequest& request)
{
	const int queryIndex = tileRequest.indexOf(QLatin1Char('?'));
	const QString path = (queryIndex >= 0) ? tileRequest.left(queryIndex) : tileRequest;

	// The image ID may contain '/': level, column and row are the last three parts
	QStringList parts = path.split(QLatin1Char('/'));
	if (parts.size() < 4){
		return false;
	}

	bool isLevelValid = false;
	bool isColumnValid = false;
	bool isRowValid = false;
	request.row = parts.takeLast().toInt(&isRowValid);
	request.column = parts.takeLast().toInt(&isColumnValid);
	request.level = parts.takeLast().toInt(&isLevelValid);
	request.imageId = parts.join(QLatin1Char('/')).toUtf8();
	if (!isLevelValid || !isColumnValid || !isRowValid || request.imageId.isEmpty()){
		return false;
	}

	request.lowerValue = 0.0;
	request.upperValue = 0.0;
	request.lutId.clear();
	if (queryIndex >= 0){
		const QUrlQuery query(tileRequest.mid(queryIndex + 1));
		const QString window = query.queryItemValue(QStringLiteral("window"), QUrl::FullyDecoded);
		ParseWindow(window, request.lowerValue, request.upperValue);
		request.lutId = query.queryItemValue(QStringLiteral("lut"), QUrl::FullyDecoded).toUtf8();
	}

	return true;
}


bool CBitmapTileService::ParseWindow(const QString& window, double& lowerValue, double& upperValue)
{
	lowerValue = 0.0;
	upperValue = 0.0;
	if (window.isEmpty()){
		return true;
	}

	const QStringList windowValues = window.split(QLatin1Char(','));
	if (windowValues.size() != 2){
		return false;
	}

	bool isLowerValid = false;
	bool isUpperValid = false;
	const double lower = windowValues[0].trimmed().toDouble(&isLowerValid);
	const double upper = windowValues[1].trimmed().toDouble(&isUpperValid);
	if (!isLowerValid || !isUpperValid){
		return false;
	}

	lowerValue = lower;
	upperValue = upper;

	return true;
}


QByteArray CBitmapTileService::EncodeTile(const QImage& tile, sdl::V1_0::imt2d::ImageFormat imageFormat)
{
	QByteArray encodedTile;
	if (tile.isNull()){
		return encodedTile;
	}

	const char* formatPtr = (imageFormat == sdl::V1_0::imt2d::ImageFormat::JPEG) ? "JPEG" : "PNG";

	QBuffer buffer(&encodedTile);
	if (!buffer.open(QIODevice::WriteOnly) || !tile.save(&buffer, formatPtr)){
		return QByteArray();
	}

	return encodedTile;
}


} // namespace imt2d

