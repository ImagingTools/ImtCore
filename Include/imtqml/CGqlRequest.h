// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtNetwork/QNetworkReply>

// ImtCore includes
#include <imtbase/CTreeItemModel.h>
#include <imtgql/CGqlRequest.h>


namespace imtqml
{


class CGqlRequest: public QObject
{
	Q_OBJECT
	Q_PROPERTY(QString state READ State WRITE SetState NOTIFY stateChanged)
	Q_PROPERTY(QString json READ GetJson WRITE SetJson NOTIFY jsonChanged)
	// The X-Request-ID of the request the last reply answers: several requests of one object may be on their way at once
	Q_PROPERTY(QString replyRequestId READ GetReplyRequestId NOTIFY replyRequestIdChanged)
	// The HTTP status of the last reply, set before the state; 0 without an answer
	Q_PROPERTY(int httpStatus READ GetHttpStatus NOTIFY httpStatusChanged)

public:
	typedef QObject BaseClass;

	Q_INVOKABLE inline bool setGqlQuery(QString query, QVariantMap headers = QVariantMap()){ return SetGqlQuery(query, headers); }

	explicit CGqlRequest(QObject* parent = nullptr);
	~CGqlRequest();

	bool SetGqlQuery(QString query, QVariantMap headers = QVariantMap());

public Q_SLOTS:
	void replyFinished();
	void errorOccurred(QNetworkReply::NetworkError code);
	void onSslErrors(const QList<QSslError>& errors);

Q_SIGNALS:
	void stateChanged(const QString& state);
	void jsonChanged(const QString& state);
	void replyRequestIdChanged(const QString& requestId);
	void httpStatusChanged(int httpStatus);

private:
	const QString &State() const;
	void SetState(const QString& newState);

	QString GetJson() const;
	void SetJson(const QString& json);

	QString GetReplyRequestId() const;

	int GetHttpStatus() const;
	void SetHttpStatus(int httpStatus);

	QString m_json;
	QString m_state;
	QString m_replyRequestId;
	int m_httpStatus;
};


} // namespace imtqml


Q_DECLARE_METATYPE(imtqml::CGqlRequest*)


