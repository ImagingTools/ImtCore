// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QVariant>
#include <QtNetwork/QNetworkReply>

// ImtCore includes
#include <imtbase/CTreeItemModel.h>


namespace imtqml
{


class CGqlModel: public imtbase::CTreeItemModel
{
	Q_OBJECT
	Q_PROPERTY(QVariant responseContext READ GetResponseContext NOTIFY responseContextChanged)
	// The HTTP status of the last answer, set before the state; 0 without an answer
	Q_PROPERTY(int httpStatus READ GetHttpStatus NOTIFY httpStatusChanged)

public:
	typedef imtbase::CTreeItemModel BaseClass;

	Q_INVOKABLE inline bool setGqlQuery(QString query, QVariantMap headers = QVariantMap()){ return SetGqlQuery(query, headers); }
	Q_INVOKABLE inline bool setGqlQuery(QString query, QVariantMap headers, QVariant responseContext){ return SetGqlQuery(query, headers, responseContext); }

	explicit CGqlModel(QObject* parent = nullptr);
	~CGqlModel();

public Q_SLOTS:
	bool SetGqlQuery(QString query, QVariantMap headers = QVariantMap(), QVariant responseContext = QVariant());
	void replyFinished();
	void errorOccurred(QNetworkReply::NetworkError code);

	static void SetGlobalAccessToken(const QString& accessToken);
	static void SetRefreshToken(const QString& refreshToken);
	static void SetProductId(const QString& productId);

	Q_INVOKABLE static QString GetGlobalAccessToken();
	Q_INVOKABLE static QString GetProductId();

	QVariant GetResponseContext() const;
	int GetHttpStatus() const;

Q_SIGNALS:
	void responseContextChanged();
	void httpStatusChanged();

public:
	static QString s_accessToken;
	static QString s_refreshToken;
	static QString s_productId;
	// The language the user sees: the server answers in it
	static QString s_languageId;

private:
	void SetResponseContext(const QVariant& responseContext);
	void SetHttpStatus(int httpStatus);

	QVariant m_responseContext;
	int m_httpStatus;
};


} // namespace imtqml


Q_DECLARE_METATYPE(imtqml::CGqlModel*)
