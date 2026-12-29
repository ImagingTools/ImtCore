// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "COrganizationIconTest.h"


// STL includes
#include <cmath>

// Qt includes
#include <QtCore/QBuffer>
#include <QtGui/QImage>

// ACF includes
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/OrganizationIcon.h>


namespace
{


constexpr int s_size = imtauth::OrganizationIcon::s_iconSize;


QByteArray Encode(const QImage& image, const char* format)
{
	QByteArray data;
	QBuffer buffer(&data);
	buffer.open(QIODevice::WriteOnly);
	image.save(&buffer, format);

	return data.toBase64();
}


QImage Decode(const QByteArray& encodedIcon)
{
	return QImage::fromData(QByteArray::fromBase64(encodedIcon), "PNG");
}


/// Green in the middle square, red in what is cut off
QImage MakeImage(int width, int height)
{
	QImage image(width, height, QImage::Format_RGB32);
	image.fill(Qt::red);

	const int side = qMin(width, height);
	for (int y = (height - side) / 2; y < (height + side) / 2; ++y){
		for (int x = (width - side) / 2; x < (width + side) / 2; ++x){
			image.setPixel(x, y, qRgb(0, 255, 0));
		}
	}

	return image;
}


} // namespace


// private slots

void COrganizationIconTest::testCreate_CutsACircleOutOfTheMiddle_data()
{
	QTest::addColumn<int>("width");
	QTest::addColumn<int>("height");
	QTest::addColumn<QByteArray>("format");

	QTest::newRow("Wide PNG") << 600 << 200 << QByteArrayLiteral("PNG");
	QTest::newRow("Tall PNG") << 200 << 600 << QByteArrayLiteral("PNG");
	QTest::newRow("Wide JPEG") << 600 << 200 << QByteArrayLiteral("JPEG");
	QTest::newRow("Smaller than the icon") << 40 << 20 << QByteArrayLiteral("PNG");
	QTest::newRow("Size of the icon") << s_size << s_size << QByteArrayLiteral("PNG");
}


void COrganizationIconTest::testCreate_CutsACircleOutOfTheMiddle()
{
	QFETCH(int, width);
	QFETCH(int, height);
	QFETCH(QByteArray, format);

	QByteArray encodedIcon;
	QString errorMessage;
	QVERIFY2(imtauth::OrganizationIcon::CreateIcon(Encode(MakeImage(width, height), format.constData()), encodedIcon, errorMessage), qPrintable(errorMessage));

	const QImage icon = Decode(encodedIcon);
	QCOMPARE(icon.size(), QSize(s_size, s_size));

	for (int y = 0; y < s_size; ++y){
		for (int x = 0; x < s_size; ++x){
			// Between the middle of the pixel and the middle of the icon; the pixels of the edge are partly transparent
			const double distance = std::hypot(x + 0.5 - s_size / 2.0, y + 0.5 - s_size / 2.0);
			const QRgb pixel = icon.pixel(x, y);
			const QByteArray place = QByteArray::number(x) + "," + QByteArray::number(y);

			if (distance > s_size / 2.0 + 1){
				QVERIFY2(qAlpha(pixel) == 0, place.constData());
			}
			else if (distance < s_size / 2.0 - 1){
				QVERIFY2(qAlpha(pixel) == 255, place.constData());
			}

			// The outermost pixels of the middle square mix with what was cut off in a JPEG only
			if (distance < s_size / 2.0 - 8){
				QVERIFY2(qGreen(pixel) > 240 && qRed(pixel) < 16, place.constData());
			}
		}
	}

	QVERIFY(qAlpha(icon.pixel(s_size / 2, 0)) > 0);
	QVERIFY(qAlpha(icon.pixel(0, s_size / 2)) > 0);
}


void COrganizationIconTest::testCreate_KeepsTheTransparencyOfTheImage()
{
	QImage image(300, 300, QImage::Format_ARGB32);
	image.fill(qRgba(0, 0, 255, 100));

	QByteArray encodedIcon;
	QString errorMessage;
	QVERIFY(imtauth::OrganizationIcon::CreateIcon(Encode(image, "PNG"), encodedIcon, errorMessage));

	const QImage icon = Decode(encodedIcon);
	QCOMPARE(qAlpha(icon.pixel(s_size / 2, s_size / 2)), 100);
	QCOMPARE(qAlpha(icon.pixel(0, 0)), 0);
}


void COrganizationIconTest::testCreate_AnIconStaysAsItIs()
{
	QByteArray encodedIcon;
	QString errorMessage;
	QVERIFY(imtauth::OrganizationIcon::CreateIcon(Encode(MakeImage(500, 300), "PNG"), encodedIcon, errorMessage));

	QByteArray encodedAgain;
	QVERIFY(imtauth::OrganizationIcon::CreateIcon(encodedIcon, encodedAgain, errorMessage));
	QCOMPARE(encodedAgain, encodedIcon);
}


void COrganizationIconTest::testCreate_RefusesOtherData_data()
{
	QTest::addColumn<QByteArray>("encodedImage");
	QTest::addColumn<QString>("expectedError");

	const QString noImage = QStringLiteral("The file is not a PNG or JPEG image");
	const QByteArray png = QByteArray::fromBase64(Encode(MakeImage(200, 200), "PNG"));

	QTest::newRow("Nothing") << QByteArray() << noImage;
	QTest::newRow("Text") << QByteArrayLiteral("Hello").toBase64() << noImage;
	QTest::newRow("No base64") << QByteArrayLiteral("<svg/>") << noImage;
	QTest::newRow("BMP") << Encode(MakeImage(200, 200), "BMP") << noImage;
	QTest::newRow("SVG") << QByteArrayLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"9\" height=\"9\"/>").toBase64() << noImage;
	QTest::newRow("Damaged") << png.left(60).toBase64() << QStringLiteral("The image could not be read");
	QTest::newRow("Too many pixels")
				<< Encode(MakeImage(imtauth::OrganizationIcon::s_maxImageDimension + 1, 1), "PNG")
				<< QStringLiteral("The image is larger than 8192 x 8192 pixels");
	QTest::newRow("Too many bytes")
				<< (png + QByteArray(imtauth::OrganizationIcon::s_maxImageBytes, 'x')).toBase64()
				<< QStringLiteral("The image is larger than 10 MB");
}


void COrganizationIconTest::testCreate_RefusesOtherData()
{
	QFETCH(QByteArray, encodedImage);
	QFETCH(QString, expectedError);

	QByteArray encodedIcon = QByteArrayLiteral("unchanged");
	QString errorMessage;
	QVERIFY(!imtauth::OrganizationIcon::CreateIcon(encodedImage, encodedIcon, errorMessage));
	QCOMPARE(errorMessage, expectedError);
	QCOMPARE(encodedIcon, QByteArrayLiteral("unchanged"));
}


I_ADD_TEST(COrganizationIconTest);
