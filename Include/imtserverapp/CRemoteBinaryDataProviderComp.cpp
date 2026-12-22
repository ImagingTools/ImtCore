// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtserverapp/CRemoteBinaryDataProviderComp.h>


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QEventLoop>
#include <QtCore/QTimer>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>


namespace imtserverapp
{


// public methods

// reimplemented (imtrest::IBinaryDataProvider)

bool CRemoteBinaryDataProviderComp::GetData(
			QByteArray& data,
			const QByteArray& dataId,
			qint64 /*readFromPosition*/,
			qint64 /*readMaxLength*/) const
{
	if (!m_commandIdAttrPtr.IsValid() || (*m_commandIdAttrPtr).isEmpty() || *m_commandIdAttrPtr != dataId){
		return false;
	}

	const QUrl url = GetRemoteUrl();
	if (!url.isValid()){
		SendErrorMessage(0, QStringLiteral("The server of the file '%1' is not configured").arg(QString::fromUtf8(dataId)), "CRemoteBinaryDataProviderComp");

		return false;
	}

	// The request runs in the calling thread, which may have no event loop of its own
	QNetworkAccessManager networkManager;
	std::unique_ptr<QNetworkReply> replyPtr(networkManager.get(QNetworkRequest(url)));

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
		SendWarningMessage(0, QStringLiteral("Request of '%1' timed out").arg(url.toString()), "CRemoteBinaryDataProviderComp");

		return false;
	}

	if (replyPtr->error() != QNetworkReply::NoError){
		SendWarningMessage(0, QStringLiteral("Request of '%1' failed: %2").arg(url.toString(), replyPtr->errorString()), "CRemoteBinaryDataProviderComp");

		return false;
	}

	data = replyPtr->readAll();

	return true;
}


// private methods

QUrl CRemoteBinaryDataProviderComp::GetRemoteUrl() const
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
	path.append(QStringLiteral("files/")).append(QString::fromUtf8(QUrl::toPercentEncoding(QString::fromUtf8(*m_remoteDataIdAttrPtr))));
	url.setPath(path, QUrl::StrictMode);

	return url;
}


} // namespace imtserverapp


