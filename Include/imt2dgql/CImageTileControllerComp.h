// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

// STL includes
#include <memory>

// Qt includes
#include <QtCore/QByteArrayList>
#include <QtCore/QMap>
#include <QtCore/QMutex>

// ACF includes
#include <icmm/IColorTransformation.h>

// ImtCore includes
#include <imtbase/IObjectCollection.h>
#include <imt2d/CBitmapTileService.h>
#include <GeneratedFiles/imt2dsdl/SDL/1.0/CPP/ImageTiles_fwd.h>
#include <GeneratedFiles/imt2dsdl/SDL/1.0/CPP/ImageTiles.h>


namespace imt2dgql
{


/**
	Serves the tile pyramid of large images (Sdl/imt2d/1.0/ImageTiles.sdl) for the QML TiledImageShape2d.
	The images are the objects of the image collection (the image ID is the object ID); an object must
	implement iimg::IBitmap with a pixel format supported by imt2d::CBitmapTileGenerator.
	Level 0 is the original resolution, every further level is half as large. The tiles are created on demand
	and kept (imt2d::CBitmapTileGenerator); the most recently used images stay loaded (MaxCachedImages).
	Gray tiles can be colored by a lookup table (LookupTables, selected by LookupTableIds as lut in the requests),
	as iview::CImageShape::SetLookupTableToImage.
*/
class CImageTileControllerComp: public sdl::V1_0::imt2d::CImageTilesGqlHandlerCompBase
{
public:
	typedef sdl::V1_0::imt2d::CImageTilesGqlHandlerCompBase BaseClass;

	static constexpr int DefaultMaxCachedImages		= 4;
	static constexpr int DefaultMaxTilesPerRequest	= 64;

	I_BEGIN_COMPONENT(CImageTileControllerComp);
		I_ASSIGN(m_imageCollectionCompPtr, "ImageCollection", "Collection of the images (objects implementing iimg::IBitmap)", true, "ImageCollection");
		I_ASSIGN(m_tileSizeAttrPtr, "TileSize", "Edge length of a tile in pixels", true, imt2d::CBitmapTileGenerator::DefaultTileSize);
		I_ASSIGN(m_tileFormatAttrPtr, "TileFormat", "Format of the encoded tiles: PNG (lossless) or JPEG", true, "PNG");
		I_ASSIGN(m_maxCachedImagesAttrPtr, "MaxCachedImages", "Number of images kept loaded with their tiles", true, DefaultMaxCachedImages);
		I_ASSIGN(m_maxTilesPerRequestAttrPtr, "MaxTilesPerRequest", "Maximum number of tiles in one GetImageTiles request", true, DefaultMaxTilesPerRequest);
		I_ASSIGN_MULTI_0(m_lookupTablesCompPtr, "LookupTables", "Lookup tables that color gray tiles: color transformations of the gray value 0..1 to RGB", false);
		I_ASSIGN_MULTI_0(m_lookupTableIdsAttrPtr, "LookupTableIds", "IDs of the lookup tables, given as lut in the requests", false);
		I_ASSIGN_MULTI_0(m_lookupTableNamesAttrPtr, "LookupTableNames", "Names of the lookup tables", false);
	I_END_COMPONENT;

protected:
	// reimplemented (sdl::V1_0::imt2d::CImageTilesGqlHandlerCompBase)
	virtual sdl::V1_0::imt2d::CTiledImageSource OnGetTiledImageSource(
				const sdl::V1_0::imt2d::CGetTiledImageSourceGqlRequest& getTiledImageSourceRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imt2d::CImageTileList OnGetImageTiles(
				const sdl::V1_0::imt2d::CGetImageTilesGqlRequest& getImageTilesRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imt2d::CLookupTableList OnGetLookupTables(
				const sdl::V1_0::imt2d::CGetLookupTablesGqlRequest& getLookupTablesRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;

	/**
		Loads the image from the collection and registers it in the tile service, if it is not loaded yet.
	*/
	bool EnsureImageLoaded(const QByteArray& imageId, QString& errorMessage) const;

	sdl::V1_0::imt2d::ImageFormat GetTileFormat() const;

	/**
		Checks the lookup table of a request: empty (no lookup table) or registered.
	*/
	bool CheckLookupTable(const QByteArray& lutId, QString& errorMessage) const;

	/**
		Fills the SDL tile with the tile for the request, encoded in the tile format.
		\return	false for an unknown image or a tile outside the pyramid.
	*/
	bool FillSdlTile(const imt2d::CBitmapTileService::TileRequest& request, sdl::V1_0::imt2d::CImageTile& sdlTile) const;

private:
	std::unique_ptr<imt2d::CBitmapTileService> m_tileServicePtr;

	mutable QMutex m_imagesMutex;
	mutable QMap<QByteArray, imtbase::IObjectCollection::DataPtr> m_loadedImages; // keeps the bitmaps alive
	mutable QByteArrayList m_imagesOrder; // the least recently used first

	I_REF(imtbase::IObjectCollection, m_imageCollectionCompPtr);
	I_ATTR(int, m_tileSizeAttrPtr);
	I_ATTR(QByteArray, m_tileFormatAttrPtr);
	I_ATTR(int, m_maxCachedImagesAttrPtr);
	I_ATTR(int, m_maxTilesPerRequestAttrPtr);
	I_MULTIREF(icmm::IColorTransformation, m_lookupTablesCompPtr);
	I_MULTIATTR(QByteArray, m_lookupTableIdsAttrPtr);
	I_MULTITEXTATTR(m_lookupTableNamesAttrPtr);
};


} // namespace imt2dgql


