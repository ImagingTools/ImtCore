// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtQuick/QQuickImageProvider>

// ImtCore includes
#include <imt2d/CBitmapTileService.h>


namespace imtqml
{


/**
	Image provider of the tiles of large images on the desktop (QML TiledImageShape, SDL TiledImageSource).
	Add it to the engine under the name "tiles" (QQmlEngine::addImageProvider; the engine takes the ownership)
	and use the URL template "image://tiles/{imageId}/{level}/{x}/{y}?window={window}&lut={lut}".
	The tiles come from the service, which must live as long as the engine.
*/
class CBitmapTileImageProvider: public QQuickImageProvider
{
public:
	explicit CBitmapTileImageProvider(const imt2d::CBitmapTileService& tileService);

	// reimplemented (QQuickImageProvider)
	virtual QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;

private:
	const imt2d::CBitmapTileService& m_tileService;
};


} // namespace imtqml


