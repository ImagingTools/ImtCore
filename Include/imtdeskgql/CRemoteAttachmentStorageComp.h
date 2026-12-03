// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QUrl>

// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtchat/IAttachmentStorage.h>
#include <imtcom/IServerConnectionInterface.h>


namespace imtdeskgql
{


/**
	Attachments kept by the server of another product (the support server), reached through its file endpoint.
	A product showing the tickets of that server stores and serves their files through it, so its clients use their own server only.
	The file endpoint takes no credentials, like the local one: an attachment ID is known only to those who see the ticket.
*/
class CRemoteAttachmentStorageComp:
			public ilog::CLoggerComponentBase,
			virtual public imtchat::IAttachmentStorage
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CRemoteAttachmentStorageComp);
		I_REGISTER_INTERFACE(imtchat::IAttachmentStorage);
		I_ASSIGN(m_serverConnectionCompPtr, "ServerConnectionInterface", "Connection to the server keeping the attachments", true, "ServerConnectionInterface");
		I_ASSIGN(m_serverPrefixAttrPtr, "ServerPrefix", "Application ID of that server in its URLs", true, "Claire");
		I_ASSIGN(m_timeoutAttrPtr, "Timeout", "Timeout of a request in seconds", true, 30);
	I_END_COMPONENT;

	// reimplemented (imtchat::IAttachmentStorage)
	virtual QByteArray StoreAttachment(const QByteArray& data, const QString& fileName, const QString& mimeType) override;
	virtual bool GetAttachment(const QByteArray& attachmentId, QByteArray& data, QString& fileName, QString& mimeType) const override;
	virtual bool DeleteAttachment(const QByteArray& attachmentId) override;
	virtual int CleanupOrphanedAttachments(int ttlMinutes = 1440) override;

private:
	QUrl GetFileUrl(const QString& fileName) const;
	bool SendRequest(const QByteArray& verb, const QString& fileName, const QByteArray& body, QByteArray& responseBody, QString& contentType) const;

private:
	I_REF(imtcom::IServerConnectionInterface, m_serverConnectionCompPtr);
	I_ATTR(QByteArray, m_serverPrefixAttrPtr);
	I_ATTR(int, m_timeoutAttrPtr);
};


} // namespace imtdeskgql


