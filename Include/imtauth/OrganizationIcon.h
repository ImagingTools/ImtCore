// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QString>


namespace imtauth
{


/**
	The icon of an organization: a small round PNG, cut out of the image the user picked.

	The circle is cut on the server, so every client draws the icon as a plain image: neither Qt Quick nor the web
	engines clip an image to a circle in the same way.
*/
namespace OrganizationIcon
{


/// Width and height of the stored icon in pixels
inline constexpr int s_iconSize = 128;

/// Largest image that is accepted, in bytes
inline constexpr int s_maxImageBytes = 10 * 1024 * 1024;

/// Largest width and height of an image that is accepted, in pixels
inline constexpr int s_maxImageDimension = 8192;


/**
	Creates the icon from an image.
	The largest centered square of the image is scaled to the size of the icon, and everything outside of its inscribed
	circle becomes transparent. An icon made by this function comes out unchanged.
	\param encodedImage	The image file (PNG or JPEG) as base64.
	\param encodedIcon	The icon, a PNG as base64.
	\return False if the image is not accepted (with \a errorMessage); \a encodedIcon is not changed then.
*/
bool CreateIcon(const QByteArray& encodedImage, QByteArray& encodedIcon, QString& errorMessage);


} // namespace OrganizationIcon


} // namespace imtauth
