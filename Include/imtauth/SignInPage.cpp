// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/SignInPage.h>


namespace imtauth
{


namespace SignInPage
{


QString GetStyle()
{
	// The confirming button comes first in every form, so Enter submits it; the row is reversed to show Deny on the left
	return QStringLiteral(
				"<style>body{font-family:'Segoe UI',sans-serif;margin:0;display:flex;align-items:center;justify-content:center;min-height:100vh;background:#f5f5f5;color:#202020}"
				"main{width:100%;max-width:400px;padding:32px;background:#fff;border:1px solid #ddd;border-radius:8px;box-sizing:border-box}"
				"h1{font-size:20px;margin:0 0 12px}p{margin:0 0 12px;line-height:1.5}.error{color:#b00020}"
				"label{display:block;margin:12px 0 4px}input[type=text],input[type=password]{width:100%;padding:8px;box-sizing:border-box;border:1px solid #bbb;border-radius:4px}"
				"label.choice{display:flex;gap:8px;align-items:center;margin:8px 0}"
				".buttons{display:flex;flex-direction:row-reverse;gap:8px;margin-top:20px}button{flex:1;padding:10px;border-radius:4px;border:1px solid #888;background:#fff;cursor:pointer}"
				"button.allow{background:#1a5fb4;border-color:#1a5fb4;color:#fff}"
				".notice{max-height:200px;overflow:auto;white-space:pre-wrap;padding:8px;margin:12px 0 0;border:1px solid #bbb;border-radius:4px}"
				".accept{display:flex;gap:8px;align-items:flex-start}"
				".separator{text-align:center;color:#666;margin:16px 0 8px}button.provider{display:block;width:100%;margin-top:8px}"
				"a.provider{display:block;padding:10px;margin:12px 0;text-align:center;border:1px solid #1a5fb4;border-radius:4px;color:#1a5fb4;text-decoration:none}</style>");
}


QString CreateMessagePage(const QString& title, const QString& message)
{
	return QStringLiteral(
				"<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
				"<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
				"<title>%1</title>"
				"<style>body{font-family:'Segoe UI',sans-serif;margin:0;display:flex;align-items:center;justify-content:center;min-height:100vh;background:#f5f5f5;color:#202020}"
				"main{max-width:420px;padding:32px;background:#fff;border:1px solid #ddd;border-radius:8px;text-align:center}"
				"h1{font-size:20px;margin:0 0 12px}p{margin:0;line-height:1.5}</style>"
				"</head><body><main><h1>%1</h1><p>%2</p></main></body></html>")
				.arg(title.toHtmlEscaped(), message.toHtmlEscaped());
}


QMap<QByteArray, QByteArray> GetSecurityHeaders(const QString& callbackUri)
{
	QMap<QByteArray, QByteArray> retVal;
	retVal.insert("cache-control", "no-store");
	retVal.insert("pragma", "no-cache");
	retVal.insert("x-frame-options", "DENY");
	retVal.insert("x-content-type-options", "nosniff");
	// Not "no-referrer": with it the browser sends the form with "Origin: null", which the check of the origin refuses
	retVal.insert("referrer-policy", "same-origin");

	QByteArray contentSecurityPolicy = QByteArrayLiteral("default-src 'none'; style-src 'unsafe-inline'; form-action 'self'");
	const QUrl callbackUrlValue(callbackUri, QUrl::StrictMode);
	if (!callbackUri.isEmpty() && callbackUrlValue.isValid() && !callbackUrlValue.host().isEmpty()){
		contentSecurityPolicy.append(' ');
		contentSecurityPolicy += GetOrigin(callbackUrlValue).toUtf8();
	}
	contentSecurityPolicy += QByteArrayLiteral("; frame-ancestors 'none'; base-uri 'none'");
	retVal.insert("content-security-policy", contentSecurityPolicy);

	return retVal;
}


QString GetOrigin(const QUrl& url)
{
	const QString scheme = url.scheme().toLower();
	QString host = url.host().toLower();
	if (host.contains(QLatin1Char(':'))){
		host = QLatin1Char('[') + host + QLatin1Char(']');
	}

	QString retVal = scheme + QStringLiteral("://") + host;
	if (url.port() != -1 && !(scheme == QStringLiteral("https") && url.port() == 443) &&
				!(scheme == QStringLiteral("http") && url.port() == 80)){
		retVal += QLatin1Char(':') + QString::number(url.port());
	}

	return retVal;
}


} // namespace SignInPage


} // namespace imtauth


