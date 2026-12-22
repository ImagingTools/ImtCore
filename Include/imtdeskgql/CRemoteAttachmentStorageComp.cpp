// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdeskgql/CRemoteAttachmentStorageComp.h>


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QEventLoop>
#include <QtCore/QFileInfo>
#include <QtCore/QTimer>
#include <QtCore/QUuid>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>


namespace imtdeskgql
{


// reimplemented (imtchat::IAttachmentStorage)

QByteArray CRemoteAttachmentStorageComp::StoreAttachment(const QByteArray& data, const QString& fileName, const QString& /*mimeType*/)
{
	QString name = QFileInfo(fileName).fileName();
	if (name.isEmpty()){
		name = QStringLiteral("attachment");
	}

	QByteArray storedId;
	QString contentType;
	if (!SendRequest(QByteArrayLiteral("POST"), name, data, storedId, contentType)){
		return QByteArray();
	}

	// The server answers with the ID and the extension of the file
	storedId = storedId.trimmed();
	const int dotIndex = storedId.lastIndexOf('.');
	if (dotIndex > 0 && !QUuid::fromString(QString::fromUtf8(storedId.left(dotIndex))).isNull()){
		storedId = storedId.left(dotIndex);
	}

	return storedId;
}


bool CRemoteAttachmentStorageComp::GetAttachment(const QByteArray& attachmentId, QByteArray& data, QString& fileName, QString& mimeType) const
{
	if (attachmentId.isEmpty()){
		return false;
	}

	if (!SendRequest(QByteArrayLiteral("GET"), QString::fromUtf8(attachmentId), QByteArray(), data, mimeType)){
		return false;
	}

	fileName = QString::fromUtf8(attachmentId);

	return true;
}


bool CRemoteAttachmentStorageComp::DeleteAttachment(const QByteArray& attachmentId)
{
	if (attachmentId.isEmpty()){
		return false;
	}

	QByteArray responseBody;
	QString contentType;

	return SendRequest(QByteArrayLiteral("DELETE"), QString::fromUtf8(attachmentId), QByteArray(), responseBody, contentType);
}


int CRemoteAttachmentStorageComp::CleanupOrphanedAttachments(int /*ttlMinutes*/)
{
	// The server keeping the attachments cleans them up itself
	return 0;
}


// private methods

QUrl CRemoteAttachmentStorageComp::GetFileUrl(const QString& fileName) const
{
	QUrl url;
	if (!m_serverConnectionCompPtr.IsValid() || !m_serverConnectionCompPtr->GetUrl(imtcom::IServerConnectionInterface::PT_HTTP, url)){
		return QUrl();
	}

	QString prefix = QString::fromUtf8(*m_serverPrefixAttrPtr);
	while (prefix.startsWith('/')){
		prefix.remove(0, 1);
	}
	while (prefix.endsWith('/')){
		prefix.chop(1);
	}

	QString path = url.path();
	if (!path.endsWith('/')){
		path.append('/');
	}
	if (!prefix.isEmpty()){
		path.append(prefix).append('/');
	}
	path.append(QStringLiteral("files/")).append(QString::fromUtf8(QUrl::toPercentEncoding(fileName)));
	url.setPath(path, QUrl::StrictMode);

	return url;
}


bool CRemoteAttachmentStorageComp::SendRequest(
			const QByteArray& verb,
			const QString& fileName,
			const QByteArray& body,
			QByteArray& responseBody,
			QString& contentType) const
{
	const QUrl url = GetFileUrl(fileName);
	if (!url.isValid()){
		SendErrorMessage(0, QStringLiteral("The server of the attachments is not configured"), "CRemoteAttachmentStorageComp");
		return false;
	}

	QNetworkRequest request(url);
	if (!body.isEmpty()){
		request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/octet-stream"));
	}

	// The request runs in the calling thread, which may have no event loop of its own
	QNetworkAccessManager networkManager;
	std::unique_ptr<QNetworkReply> replyPtr(networkManager.sendCustomRequest(request, verb, body));

	QEventLoop loop;
	QTimer timer;
	timer.setSingleShot(true);
	QObject::connect(replyPtr.get(), &QNetworkReply::finished, &loop, &QEventLoop::quit);
	QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
	timer.start(qMax(1, *m_timeoutAttrPtr) * 1000);
	if (!replyPtr->isFinished()){
		loop.exec();
	}

	if (!replyPtr->isFinished()){
		replyPtr->abort();
		SendWarningMessage(0, QStringLiteral("Attachment request '%1 %2' timed out").arg(QString::fromUtf8(verb), url.toString()), "CRemoteAttachmentStorageComp");
		return false;
	}

	if (replyPtr->error() != QNetworkReply::NoError){
		SendWarningMessage(0, QStringLiteral("Attachment request '%1 %2' failed: %3").arg(QString::fromUtf8(verb), url.toString(), replyPtr->errorString()), "CRemoteAttachmentStorageComp");
		return false;
	}

	responseBody = replyPtr->readAll();
	contentType = replyPtr->header(QNetworkRequest::ContentTypeHeader).toString();

	return true;
}


} // namespace imtdeskgql


