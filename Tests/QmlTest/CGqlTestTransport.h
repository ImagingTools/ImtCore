// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtCore/QStringList>
#include <QtCore/QUrl>
#include <QtCore/QVariantMap>
#include <QtQml/QQmlNetworkAccessManagerFactory>


namespace imtqmltest
{


/**
	Replaces the GraphQL server for QML tests: records the body of every POST sent by the QML engine
	and answers it with the configured response.
*/
class CGqlTestTransport: public QObject
{
	Q_OBJECT
	Q_PROPERTY(int requestCount READ GetRequestCount NOTIFY requestReceived)
	Q_PROPERTY(QString lastRequestBody READ GetLastRequestBody NOTIFY requestReceived)
	// header names are lower case
	Q_PROPERTY(QVariantMap lastRequestHeaders READ GetLastRequestHeaders NOTIFY requestReceived)
	Q_PROPERTY(QString responseBody READ GetResponseBody WRITE SetResponseBody NOTIFY responseChanged)
	Q_PROPERTY(int responseStatus READ GetResponseStatus WRITE SetResponseStatus NOTIFY responseChanged)

public:
	explicit CGqlTestTransport(QObject* parentPtr = nullptr);

	int GetRequestCount() const;
	QString GetLastRequestBody() const;
	QVariantMap GetLastRequestHeaders() const;
	QString GetResponseBody() const;
	void SetResponseBody(const QString& responseBody);
	int GetResponseStatus() const;
	void SetResponseStatus(int responseStatus);

	/**
		Register a request sent by the client.
		\param responseStatus	HTTP status of the response: the next one queued for its command, otherwise \c responseStatus.
		\return body of the response to it: the next one queued for its command, otherwise \c responseBody.
	*/
	QByteArray RegisterRequest(const QByteArray& requestBody, const QVariantMap& requestHeaders, int& responseStatus, int& responseDelay);

	Q_INVOKABLE void reset();

	/**
		Answer the next request of \a commandId with \a responseBody; several calls are answered in order.
	*/
	Q_INVOKABLE void queueResponse(const QString& commandId, const QString& responseBody);

	/**
		Answer the next request of \a commandId with the HTTP status \a status; several calls are answered in order.
	*/
	Q_INVOKABLE void queueStatus(const QString& commandId, int status);

	/**
		Answer the next request of \a commandId \a delay ms later; several calls are answered in order.
	*/
	Q_INVOKABLE void queueDelay(const QString& commandId, int delay);

	/**
		All requests since the last reset, in the order they were sent: {commandId, body, headers}; header names are lower case.
	*/
	Q_INVOKABLE QVariantList requests() const;

	/**
		Command IDs of all requests since the last reset, in the order they were sent.
	*/
	Q_INVOKABLE QStringList requestedCommands() const;

	/**
		Parse a request body with the server-side GraphQL parser.
		\return {parsed, requestType, commandId, fields, params}; fields are nested maps with \c true for leaf fields.
	*/
	Q_INVOKABLE QVariantMap parseRequest(const QString& requestBody) const;
	Q_INVOKABLE QVariantMap parseLastRequest() const;

	/**
		URLs the client opened with Qt.openUrlExternally since the last reset; no browser is started.
	*/
	Q_INVOKABLE QStringList openedUrls() const;

public Q_SLOTS:
	/**
		Handler of QDesktopServices for http, https and file.
	*/
	void OpenUrl(const QUrl& url);

Q_SIGNALS:
	void requestReceived();
	void responseChanged();

private:
	int m_requestCount;
	QByteArray m_lastRequestBody;
	QVariantMap m_lastRequestHeaders;
	QByteArray m_responseBody;
	int m_responseStatus;
	QMap<QString, QList<QByteArray>> m_queuedResponses;
	QMap<QString, QList<int>> m_queuedStatuses;
	QMap<QString, QList<int>> m_queuedDelays;
	QStringList m_requestedCommands;
	QVariantList m_requests;
	QStringList m_openedUrls;
};


class CGqlTestNetworkAccessManagerFactory: public QQmlNetworkAccessManagerFactory
{
public:
	explicit CGqlTestNetworkAccessManagerFactory(CGqlTestTransport& transport);

	// reimplemented (QQmlNetworkAccessManagerFactory)
	virtual QNetworkAccessManager* create(QObject* parentPtr) override;

private:
	CGqlTestTransport& m_transport;
};


} // namespace imtqmltest


