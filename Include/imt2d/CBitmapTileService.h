// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

// STL includes
#include <memory>

// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QByteArrayList>
#include <QtCore/QVector>
#include <QtCore/QMap>
#include <QtCore/QMutex>
#include <QtCore/QString>
#include <QtGui/QImage>

// ImtCore includes
#include <imt2d/CBitmapTileGenerator.h>

// Generated includes
#include <GeneratedFiles/imt2dsdl/SDL/1.0/CPP/PaintSystem.h>


namespace imt2d
{

/**
	Tiles of registered bitmaps for the QML TiledImageShape, addressed as in the URL template of TiledImageSource:
	"{imageId}/{level}/{x}/{y}?window={window}&lut={lut}". The window is "lower,upper" (see
	CBitmapTileGenerator::SetWindow); empty or missing: the full range of the pixel format. The LUT is the ID of a
	registered lookup table (icmm::IColorTransformation, see CBitmapTileGenerator::SetColorTransformation) that colors
	gray tiles after the window; empty or missing: no lookup table.
	The desktop serves the tiles through an image provider (imtqml::CBitmapTileImageProvider, "image://tiles/..."),
	a server through the GraphQL query GetImageTiles (imt2dgql::CImageTileControllerComp). Thread-safe.
*/
class CBitmapTileService
{
public:
	struct TileRequest
	{
		QByteArray imageId;
		int level = 0;
		int column = 0;
		int row = 0;
		double lowerValue = 0.0;
		double upperValue = 0.0;
		QByteArray lutId;
	};

	explicit CBitmapTileService(int tileSize = CBitmapTileGenerator::DefaultTileSize);

	/**
		Registers the bitmap under the ID; it is not owned and must live until it is unregistered.
	*/
	void RegisterBitmap(const QByteArray& imageId, const iimg::IBitmap* bitmapPtr);
	void UnregisterBitmap(const QByteArray& imageId);
	bool IsRegistered(const QByteArray& imageId) const;

	/**
		Registers the lookup table under the ID; the color table is created here, the transformation is not kept.
	*/
	void RegisterLookupTable(const QByteArray& lutId, const icmm::IColorTransformation& colorTransformation);
	void UnregisterLookupTable(const QByteArray& lutId);
	bool HasLookupTable(const QByteArray& lutId) const;
	QByteArrayList GetLookupTableIds() const;

	/**
		The tile for the request "{imageId}/{level}/{x}/{y}?window=lower,upper&lut=lutId"; a null image for an unknown
		image, tile or lookup table.
	*/
	QImage GetTile(const QString& tileRequest) const;

	/**
		The tile for the request; a null image for an unknown image, tile or lookup table.
	*/
	QImage GetTile(const TileRequest& request) const;

	/**
		Fills the source of a TiledImageShape for the registered bitmap.
		urlTemplate: the URL of the tiles with the placeholders,
		e.g. "image://tiles/{imageId}/{level}/{x}/{y}?window={window}&lut={lut}".
	*/
	bool FillSdlSource(
				const QByteArray& imageId,
				const QString& urlTemplate,
				const QString& window,
				sdl::V1_0::imt2d::CTiledImageSource& sdlSource,
				const QByteArray& lutId = QByteArray()) const;

	static bool ParseTileRequest(const QString& tileRequest, TileRequest& request);

	/**
		Reads the window "lower,upper"; an empty or invalid window gives 0, 0 (the full range of the pixel format).
		\return	false for a window that is not empty and invalid.
	*/
	static bool ParseWindow(const QString& window, double& lowerValue, double& upperValue);

	/**
		The tile encoded as PNG or JPEG (SVG is not possible for a tile: PNG); empty if the encoding failed.
	*/
	static QByteArray EncodeTile(const QImage& tile, sdl::V1_0::imt2d::ImageFormat imageFormat);

private:
	struct ImageInfo
	{
		std::shared_ptr<CBitmapTileGenerator> generatorPtr;
		double lowerValue = 0.0;
		double upperValue = 0.0;
		QByteArray lutId;
	};

	int m_tileSize;
	mutable QMutex m_mutex;
	mutable QMap<QByteArray, ImageInfo> m_images; // the generators create tiles on demand and keep them
	QMap<QByteArray, QVector<QRgb>> m_lookupTables; // the color tables of the lookup tables
};


} // namespace imt2d


