// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <atomic>

// Qt includes
#include <QtWebSockets/QtWebSockets>
#include <QtCore/QPointer>

// ImtCore includes
#include <imthttp/ITransport.h>


namespace imthttp
{


class CWebSocketSender: public QObject, virtual public ITransport
{
	Q_OBJECT
public:
	CWebSocketSender(QWebSocket* webSocketPtr);
	QPointer<QWebSocket> GetSocket() const;

	/**
		The socket is disconnected: nothing is sent any more. It can be called from any thread.
	*/
	void Close();

	// reimplemented (ITransport)
	virtual bool SendData(const QByteArray& data) const override;

public Q_SLOTS:
	void OnSendTextMessage(const QByteArray& data) const;

Q_SIGNALS:
	void SendTextMessage(const QByteArray& data) const;

private:
	// The socket is used only in the thread of the sender, the other threads see only the flag
	QPointer<QWebSocket> m_webSocketPtr;
	std::atomic<bool> m_isClosed{false};
};


} // namespace imthttp
