// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtqml/CGqlModel.h>


// Qt includes
#include <QtQml/QQmlEngine>
#include <QtNetwork/QNetworkAccessManager>

// ImtCore includes
#include <imtbase/imtbase.h>
#include <imtqml/CNetworkEventInterceptor.h>


namespace imtqml
{


QString CGqlModel::s_accessToken = QString();
QString CGqlModel::s_refreshToken = QString();
QString CGqlModel::s_productId = QString();
QString CGqlModel::s_languageId = QString();


CGqlModel::CGqlModel(QObject *parent)
	:BaseClass(parent),
	m_httpStatus(0)
{
}


CGqlModel::~CGqlModel()
{
}


bool CGqlModel::SetGqlQuery(QString query, QVariantMap headers, QVariant responseContext)
{
	QQmlEngine* engine = qmlEngine(this);
	if (engine != nullptr){
		SetState("Loading");
		QNetworkAccessManager* accessManager = engine->networkAccessManager();

		QUrl requestUrl = engine->baseUrl();

		QString urlPath = requestUrl.path();
		urlPath.append("/graphql");
		requestUrl.setPath(urlPath);

		QNetworkRequest networkRequest = QNetworkRequest(requestUrl);
		networkRequest.setHeader(QNetworkRequest::ContentTypeHeader, QVariant("application/x-www-form-urlencoded"));

		QStringList keys = headers.keys();
		for (QString& key: keys){
			networkRequest.setRawHeader(key.toLatin1(), headers.value(key).toByteArray());
		}

		if (!s_productId.isEmpty()){
			if (!networkRequest.hasRawHeader("productId")){
				networkRequest.setRawHeader("productId", s_productId.toUtf8());
			}
		}

		if (!s_accessToken.isEmpty()){
			if (!networkRequest.hasRawHeader(imtbase::s_authenticationTokenHeaderId)){
				networkRequest.setRawHeader(imtbase::s_authenticationTokenHeaderId, s_accessToken.toUtf8());
			}
		}

		if (!s_languageId.isEmpty() && !networkRequest.hasRawHeader(imtbase::s_languageIdHeaderId)){
			networkRequest.setRawHeader(imtbase::s_languageIdHeaderId, s_languageId.toUtf8());
		}

		QNetworkReply* replyPtr = accessManager->post(networkRequest, query.toUtf8());
		if (replyPtr != nullptr){
			replyPtr->setProperty("requestBody", query.toUtf8());
			replyPtr->setProperty("responseContext", responseContext);

			replyPtr->ignoreSslErrors();
			connect(replyPtr, &QNetworkReply::finished, this, &CGqlModel::replyFinished);
			connect(replyPtr, &QNetworkReply::errorOccurred, this, &CGqlModel::errorOccurred);
			CNetworkEventInterceptor::Instance()->InterceptRequest(replyPtr, this);
		}

		return true;
	}

	return false;
}


QVariant CGqlModel::GetResponseContext() const
{
	return m_responseContext;
}


void CGqlModel::SetResponseContext(const QVariant& responseContext)
{
	if (m_responseContext != responseContext){
		m_responseContext = responseContext;
		emit responseContextChanged();
	}
}


void CGqlModel::replyFinished()
{
	QNetworkReply* reply = dynamic_cast<QNetworkReply*>(sender());
	if(reply){
		SetResponseContext(reply->property("responseContext"));

		int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		SetHttpStatus(statusCode);

		if (statusCode == 401){
			SetState("Unauthorized");
		}
		else if (statusCode == 403){
			SetState("Forbidden");
		}
		else{
			QByteArray representationData = reply->readAll();
			bool result = CreateFromJson(representationData);
			if (result){
				if (State() == "Ready"){
					SetState("Loading");
				}

				SetState("Ready");
			}
			else{
				SetState("Error");
			}
		}
		reply->deleteLater();
	}
}


void CGqlModel::errorOccurred(QNetworkReply::NetworkError /*code*/)
{
	QNetworkReply* networkReplyPtr = dynamic_cast<QNetworkReply*>(sender());
	if (networkReplyPtr != nullptr){
		qDebug() << "CGqlModel errorOccurred: " << networkReplyPtr->errorString();

		networkReplyPtr->deleteLater();
	}
}


void CGqlModel::SetGlobalAccessToken(const QString &accessToken)
{
	if (s_accessToken != accessToken){
		s_accessToken = accessToken;
	}
}


void CGqlModel::SetRefreshToken(const QString& refreshToken)
{
	if (s_refreshToken != refreshToken){
		s_refreshToken = refreshToken;
	}
}


void CGqlModel::SetProductId(const QString& productId)
{
	if (s_productId != productId){
		s_productId = productId;
	}
}


QString CGqlModel::GetGlobalAccessToken()
{
	return s_accessToken;
}


QString CGqlModel::GetProductId()
{
	return s_productId;
}


int CGqlModel::GetHttpStatus() const
{
	return m_httpStatus;
}


void CGqlModel::SetHttpStatus(int httpStatus)
{
	if (m_httpStatus != httpStatus){
		m_httpStatus = httpStatus;

		Q_EMIT httpStatusChanged();
	}
}


} // namespace imtqml
