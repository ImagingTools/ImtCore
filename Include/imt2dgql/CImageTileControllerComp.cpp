// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imt2dgql/CImageTileControllerComp.h>


// STL includes
#include <algorithm>

// Qt includes
#include <QtCore/QMutexLocker>

// ACF includes
#include <iimg/IBitmap.h>

// ImtCore includes
#include <imt2d/CBitmapTileGenerator.h>
#include <GeneratedFiles/imt2dsdl/SDL/1.0/CPP/ImageTiles.h>
#include <GeneratedFiles/imt2dsdl/SDL/1.0/CPP/PaintSystem.h>


namespace imt2dgql
{


// protected methods

// reimplemented (sdl::V1_0::imt2d::CImageTilesGqlHandlerCompBase)

sdl::V1_0::imt2d::CTiledImageSource CImageTileControllerComp::OnGetTiledImageSource(
			const sdl::V1_0::imt2d::CGetTiledImageSourceGqlRequest& getTiledImageSourceRequest,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& errorMessage) const
{
	sdl::V1_0::imt2d::CTiledImageSource response;

	const sdl::V1_0::imt2d::GetTiledImageSourceRequestArguments arguments = getTiledImageSourceRequest.GetRequestedArguments();
	if (!arguments.input || !arguments.input->imageId){
		errorMessage = QStringLiteral("Image ID is missing");

		return response;
	}

	const QByteArray imageId = *arguments.input->imageId;
	const QString window = arguments.input->window.value_or(QString());
	const QByteArray lutId = arguments.input->lut.value_or(QByteArray());

	double lowerValue = 0.0;
	double upperValue = 0.0;
	if (!imt2d::CBitmapTileService::ParseWindow(window, lowerValue, upperValue)){
		errorMessage = QStringLiteral("Invalid window '%1', expected 'lower,upper'").arg(window);

		return response;
	}

	if (!CheckLookupTable(lutId, errorMessage)){
		return response;
	}

	if (!EnsureImageLoaded(imageId, errorMessage)){
		return response;
	}

	// The tiles are loaded with GetImageTiles: no URL template
	if (!m_tileServicePtr->FillSdlSource(imageId, QString(), window, response, lutId)){
		errorMessage = QStringLiteral("Image '%1' is not available").arg(QString::fromUtf8(imageId));
	}

	return response;
}


sdl::V1_0::imt2d::CImageTileList CImageTileControllerComp::OnGetImageTiles(
			const sdl::V1_0::imt2d::CGetImageTilesGqlRequest& getImageTilesRequest,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& errorMessage) const
{
	sdl::V1_0::imt2d::CImageTileList response;

	const sdl::V1_0::imt2d::GetImageTilesRequestArguments arguments = getImageTilesRequest.GetRequestedArguments();
	if (!arguments.input || !arguments.input->imageId){
		errorMessage = QStringLiteral("Image ID is missing");

		return response;
	}

	const QByteArray imageId = *arguments.input->imageId;
	const QString window = arguments.input->window.value_or(QString());

	imt2d::CBitmapTileService::TileRequest tileRequest;
	tileRequest.imageId = imageId;
	tileRequest.lutId = arguments.input->lut.value_or(QByteArray());
	if (!imt2d::CBitmapTileService::ParseWindow(window, tileRequest.lowerValue, tileRequest.upperValue)){
		errorMessage = QStringLiteral("Invalid window '%1', expected 'lower,upper'").arg(window);

		return response;
	}

	if (!CheckLookupTable(tileRequest.lutId, errorMessage)){
		return response;
	}

	const int tilesCount = arguments.input->tiles ? int(arguments.input->tiles->size()) : 0;
	const int maxTilesPerRequest = m_maxTilesPerRequestAttrPtr.IsValid() ? *m_maxTilesPerRequestAttrPtr : DefaultMaxTilesPerRequest;
	if (tilesCount > maxTilesPerRequest){
		errorMessage = QStringLiteral("Too many tiles in one request: %1, at most %2").arg(tilesCount).arg(maxTilesPerRequest);

		return response;
	}

	if (!EnsureImageLoaded(imageId, errorMessage)){
		return response;
	}

	response.imageId = imageId;
	if (!window.isEmpty()){
		response.window = window;
	}
	if (!tileRequest.lutId.isEmpty()){
		response.lut = tileRequest.lutId;
	}

	imtsdl::TElementList<sdl::V1_0::imt2d::CImageTile>& tileList = response.tiles.emplace();

	for (int tileIndex = 0; tileIndex < tilesCount; ++tileIndex){
		const istd::TNullableValue<sdl::V1_0::imt2d::CTileIndex>& sdlTileIndex = (*arguments.input->tiles)[tileIndex];
		if (!sdlTileIndex || !sdlTileIndex->level || !sdlTileIndex->column || !sdlTileIndex->row){
			continue;
		}

		tileRequest.level = *sdlTileIndex->level;
		tileRequest.column = *sdlTileIndex->column;
		tileRequest.row = *sdlTileIndex->row;

		// A tile outside the pyramid is left out
		sdl::V1_0::imt2d::CImageTile sdlTile;
		if (FillSdlTile(tileRequest, sdlTile)){
			tileList.append(sdlTile);
		}
	}

	return response;
}


sdl::V1_0::imt2d::CLookupTableList CImageTileControllerComp::OnGetLookupTables(
			const sdl::V1_0::imt2d::CGetLookupTablesGqlRequest& /*getLookupTablesRequest*/,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imt2d::CLookupTableList response;
	imtsdl::TElementList<sdl::V1_0::imt2d::CLookupTable>& lookupTables = response.lookupTables.emplace();

	// In the order of the component attributes
	const int lookupTablesCount = std::min(m_lookupTablesCompPtr.GetCount(), m_lookupTableIdsAttrPtr.GetCount());
	for (int index = 0; index < lookupTablesCount; ++index){
		const QByteArray lutId = m_lookupTableIdsAttrPtr[index];
		if (lutId.isEmpty() || !m_tileServicePtr || !m_tileServicePtr->HasLookupTable(lutId)){
			continue;
		}

		sdl::V1_0::imt2d::CLookupTable lookupTable;
		lookupTable.id = lutId;
		lookupTable.name = (index < m_lookupTableNamesAttrPtr.GetCount()) ? m_lookupTableNamesAttrPtr[index] : QString::fromUtf8(lutId);
		lookupTables.append(lookupTable);
	}

	return response;
}


// reimplemented (icomp::CComponentBase)

void CImageTileControllerComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	const int tileSize = m_tileSizeAttrPtr.IsValid() ? *m_tileSizeAttrPtr : imt2d::CBitmapTileGenerator::DefaultTileSize;

	m_tileServicePtr = std::make_unique<imt2d::CBitmapTileService>(std::max(1, tileSize));

	// The color tables are created once; the transformations are not used afterwards
	const int lookupTablesCount = std::min(m_lookupTablesCompPtr.GetCount(), m_lookupTableIdsAttrPtr.GetCount());
	for (int index = 0; index < lookupTablesCount; ++index){
		const icmm::IColorTransformation* colorTransformationPtr = m_lookupTablesCompPtr[index];
		const QByteArray lutId = m_lookupTableIdsAttrPtr[index];
		if (colorTransformationPtr != nullptr && !lutId.isEmpty()){
			m_tileServicePtr->RegisterLookupTable(lutId, *colorTransformationPtr);
		}
	}
}


bool CImageTileControllerComp::EnsureImageLoaded(const QByteArray& imageId, QString& errorMessage) const
{
	if (!m_imageCollectionCompPtr.IsValid() || !m_tileServicePtr){
		errorMessage = QStringLiteral("Image collection is not set");
		SendErrorMessage(0, errorMessage, "CImageTileControllerComp");

		return false;
	}

	QMutexLocker locker(&m_imagesMutex);

	if (m_loadedImages.contains(imageId)){
		m_imagesOrder.removeOne(imageId);
		m_imagesOrder.append(imageId);

		return true;
	}

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!m_imageCollectionCompPtr->GetObjectData(imageId, dataPtr) || !dataPtr.IsValid()){
		errorMessage = QStringLiteral("Image '%1' does not exist").arg(QString::fromUtf8(imageId));

		return false;
	}

	const iimg::IBitmap* bitmapPtr = dynamic_cast<const iimg::IBitmap*>(dataPtr.GetPtr());
	if (bitmapPtr == nullptr){
		errorMessage = QStringLiteral("Object '%1' is not an image").arg(QString::fromUtf8(imageId));

		return false;
	}

	if (!imt2d::CBitmapTileGenerator::IsPixelFormatSupported(bitmapPtr->GetPixelFormat())){
		errorMessage = QStringLiteral("The pixel format of the image '%1' is not supported").arg(QString::fromUtf8(imageId));

		return false;
	}

	m_tileServicePtr->RegisterBitmap(imageId, bitmapPtr);
	m_loadedImages.insert(imageId, dataPtr);
	m_imagesOrder.append(imageId);

	// The least recently used images are released; the bitmap lives until it is unregistered
	const int maxCachedImages = std::max(1, m_maxCachedImagesAttrPtr.IsValid() ? *m_maxCachedImagesAttrPtr : DefaultMaxCachedImages);
	while (m_imagesOrder.size() > maxCachedImages){
		const QByteArray releasedImageId = m_imagesOrder.takeFirst();
		m_tileServicePtr->UnregisterBitmap(releasedImageId);
		m_loadedImages.remove(releasedImageId);
	}

	return true;
}


bool CImageTileControllerComp::CheckLookupTable(const QByteArray& lutId, QString& errorMessage) const
{
	if (lutId.isEmpty() || (m_tileServicePtr && m_tileServicePtr->HasLookupTable(lutId))){
		return true;
	}

	errorMessage = QStringLiteral("Unknown lookup table '%1'").arg(QString::fromUtf8(lutId));

	return false;
}


sdl::V1_0::imt2d::ImageFormat CImageTileControllerComp::GetTileFormat() const
{
	if (m_tileFormatAttrPtr.IsValid() && (*m_tileFormatAttrPtr).toUpper() == "JPEG"){
		return sdl::V1_0::imt2d::ImageFormat::JPEG;
	}

	return sdl::V1_0::imt2d::ImageFormat::PNG;
}


bool CImageTileControllerComp::FillSdlTile(
			const imt2d::CBitmapTileService::TileRequest& request,
			sdl::V1_0::imt2d::CImageTile& sdlTile) const
{
	const QImage tile = m_tileServicePtr->GetTile(request);
	if (tile.isNull()){
		return false;
	}

	const sdl::V1_0::imt2d::ImageFormat tileFormat = GetTileFormat();
	const QByteArray encodedTile = imt2d::CBitmapTileService::EncodeTile(tile, tileFormat);
	if (encodedTile.isEmpty()){
		return false;
	}

	sdlTile.level = request.level;
	sdlTile.column = request.column;
	sdlTile.row = request.row;
	sdlTile.width = tile.width();
	sdlTile.height = tile.height();
	sdlTile.imageFormat = tileFormat;
	sdlTile.imageData = QString::fromLatin1(encodedTile.toBase64());

	return true;
}


} // namespace imt2dgql


