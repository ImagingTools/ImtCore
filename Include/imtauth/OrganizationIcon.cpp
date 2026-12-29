// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/OrganizationIcon.h>


// Qt includes
#include <QtCore/QBuffer>
#include <QtGui/QColorSpace>
#include <QtGui/QImage>
#include <QtGui/QImageReader>
#include <QtGui/QPainter>


namespace imtauth
{


namespace OrganizationIcon
{


namespace
{


/// Longest base64 text of an accepted image
constexpr qsizetype s_maxEncodedLength = (s_maxImageBytes + 2) / 3 * 4;


QImage CreateCircleMask()
{
	QImage mask(s_iconSize, s_iconSize, QImage::Format_ARGB32_Premultiplied);
	mask.fill(Qt::transparent);

	QPainter painter(&mask);
	painter.setRenderHint(QPainter::Antialiasing);
	painter.setPen(Qt::NoPen);
	painter.setBrush(Qt::black);
	painter.drawEllipse(0, 0, s_iconSize, s_iconSize);
	painter.end();

	return mask;
}


// The smaller of the two alpha values is taken, not their product: the edge of an icon does not get thinner when it is cut again
void CutCircle(QImage& icon)
{
	const QImage mask = CreateCircleMask();

	for (int y = 0; y < s_iconSize; ++y){
		QRgb* iconLinePtr = reinterpret_cast<QRgb*>(icon.scanLine(y));
		const QRgb* maskLinePtr = reinterpret_cast<const QRgb*>(mask.constScanLine(y));

		for (int x = 0; x < s_iconSize; ++x){
			const QRgb pixel = iconLinePtr[x];
			const int alpha = qMin(qAlpha(pixel), qAlpha(maskLinePtr[x]));

			// No color of the picked image is left outside of the circle
			iconLinePtr[x] = alpha == 0 ? 0 : qRgba(qRed(pixel), qGreen(pixel), qBlue(pixel), alpha);
		}
	}
}


} // anonymous namespace


bool CreateIcon(const QByteArray& encodedImage, QByteArray& encodedIcon, QString& errorMessage)
{
	// Before the text is decoded: a large request must not take the memory twice
	if (encodedImage.size() > s_maxEncodedLength){
		errorMessage = QStringLiteral("The image is larger than %1 MB").arg(s_maxImageBytes / (1024 * 1024));
		return false;
	}

	const QByteArray::FromBase64Result decodedImage = QByteArray::fromBase64Encoding(encodedImage, QByteArray::AbortOnBase64DecodingErrors);
	QByteArray imageData = decodedImage.decoded;

	QBuffer imageBuffer(&imageData);
	imageBuffer.open(QIODevice::ReadOnly);

	// Only the raster formats the client offers: the other image plugins of the server do not read what a user sends
	QImageReader reader(&imageBuffer);
	const QByteArray format = reader.format();
	if (!decodedImage || (format != QByteArrayLiteral("png") && format != QByteArrayLiteral("jpeg"))){
		errorMessage = QStringLiteral("The file is not a PNG or JPEG image");
		return false;
	}

	// Checked in the header, before the pixels are decoded
	const QSize imageSize = reader.size();
	if (!imageSize.isValid()){
		errorMessage = QStringLiteral("The image could not be read");
		return false;
	}

	if (imageSize.width() > s_maxImageDimension || imageSize.height() > s_maxImageDimension){
		errorMessage = QStringLiteral("The image is larger than %1 x %1 pixels").arg(s_maxImageDimension);
		return false;
	}

	// A photo of a phone holds its rotation separately
	reader.setAutoTransform(true);

	const QImage image = reader.read();
	if (image.isNull()){
		errorMessage = QStringLiteral("The image could not be read");
		return false;
	}

	const int side = qMin(image.width(), image.height());
	QImage icon = image.copy((image.width() - side) / 2, (image.height() - side) / 2, side, side);
	if (side != s_iconSize){
		icon = icon.scaled(s_iconSize, s_iconSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
	}

	// The icon is stored without a color space, which means sRGB; photos often have a wider one
	if (icon.colorSpace().isValid()){
		icon.convertToColorSpace(QColorSpace(QColorSpace::SRgb));
	}
	icon = icon.convertToFormat(QImage::Format_ARGB32);

	CutCircle(icon);

	// The texts, the resolution and the color space of the picked file do not go into the icon
	const QImage result(icon.constBits(), s_iconSize, s_iconSize, icon.bytesPerLine(), QImage::Format_ARGB32);

	QByteArray iconData;
	QBuffer iconBuffer(&iconData);
	iconBuffer.open(QIODevice::WriteOnly);
	if (!result.save(&iconBuffer, "PNG")){
		errorMessage = QStringLiteral("The icon could not be created");
		return false;
	}

	encodedIcon = iconData.toBase64();

	return true;
}


} // namespace OrganizationIcon


} // namespace imtauth
