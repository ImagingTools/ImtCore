// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QMap>
#include <QtCore/QString>
#include <QtCore/QUrl>


namespace imtauth
{


/**
	Common parts of the pages the server shows in the browser during a sign-in.
*/
namespace SignInPage
{


/**
	Style element of a page with a form.
*/
QString GetStyle();

/**
	Page with a title and a text, without a form.
*/
QString CreateMessagePage(const QString& title, const QString& message);

/**
	Headers of every page of the sign-in: not cached, not shown in a frame, no scripts.
	\param callbackUri	[optional] address the form may be redirected to.
*/
QMap<QByteArray, QByteArray> GetSecurityHeaders(const QString& callbackUri = QString());

/**
	Origin of a URL as a browser sends it: scheme, host and the port if it is not the default one.
*/
QString GetOrigin(const QUrl& url);


} // namespace SignInPage


} // namespace imtauth


