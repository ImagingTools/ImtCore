// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtqml/CBitmapTileImageProvider.h>


namespace imtqml
{


// public methods

CBitmapTileImageProvider::CBitmapTileImageProvider(const imt2d::CBitmapTileService& tileService)
:	QQuickImageProvider(QQuickImageProvider::Image, QQmlImageProviderBase::ForceAsynchronousImageLoading),
	m_tileService(tileService)
{
}


// reimplemented (QQuickImageProvider)

QImage CBitmapTileImageProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize)
{
	QImage tile = m_tileService.GetTile(id);

	if (size != nullptr){
		*size = tile.size();
	}

	if (!tile.isNull() && requestedSize.isValid() && requestedSize != tile.size()){
		tile = tile.scaled(requestedSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
	}

	return tile;
}


} // namespace imtqml


