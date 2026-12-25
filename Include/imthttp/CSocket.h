// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

// ACF includes
#include <istd/TDelPtr.h>

// ImtCore  includes
#include <imthttp/CConnectionTimeoutBehavior.h>
#include <imthttp/IRequest.h>
#include <imthttp/IResponse.h>
#include <imthttp/IStreamingResponseSender.h>


// Qt includes
#include <QtCore/QPointer>
#include <QtNetwork/QTcpSocket>
#include <QtNetwork/QSslConfiguration>


namespace imthttp
{


class CMultiThreadServer;
class CTcpConnection;
class CSocketTimeoutWatcher;


class CSocket: public QObject
{
	Q_OBJECT
public:
	CSocket(CTcpConnection* connectionPtr, imthttp::IRequest* request, bool secureConnection, const QSslConfiguration& sslConfiguration, qintptr socketDescriptor);
	~CSocket();

public Q_SLOTS:
	void HandleReadyRead();
	void Disconnected();
	void OnSendResponse(QByteArray data);

	/**
		Send a response with a body that is read by parts (see IStreamingResponse): the head is written at once, the body is
		streamed while the client reads it. The next request is parsed after the whole body is sent.
		\param	response			Response, it should be IStreamingResponse.
		\param	isConnectionClosing	The connection is closed after the response (see IRequest::IsConnectionPersistent()).
		\param	isBodyOmitted		The response is the answer to \c HEAD (see IRequest::IsResponseBodyOmitted()).
		\param	isChunkedAllowed	The client supports the chunked encoding (see IRequest::IsChunkedResponseAllowed()).
	*/
	void OnSendStreamingResponse(imthttp::ConstResponsePtr response, bool isConnectionClosing, bool isBodyOmitted, bool isChunkedAllowed);
	void Abort();
	void OnHandleSslErrors(QList<QSslError> errorList);

private:
	/**
		Some data of the socket are sent: if the request waits for it, it is finished now.
	*/
	void OnBytesWritten();

	/**
		The response to the request that is being processed is written: the next request can be parsed as soon as the response is
		sent to the network, that is when the write buffer of the socket is empty (a slow client can receive a big response for a long time).
	*/
	void FinishRequest();

	/**
		The response cannot be sent: the client gets the error message of the protocol, if it has one.
	*/
	void SendServerError();

	/**
		The data of the socket are not a valid request: the client gets the message of the protocol (for HTTP \c 400) and
		the connection is closed.
	*/
	void RejectRequest();

	/**
		The request is refused after its head, before its body is received (for HTTP \c 413 or \c 401): the client gets the
		message and the connection is closed. The request is not handled.
	*/
	void RejectRequest(const QByteArray& message);

private:
	CTcpConnection* m_connectionPtr;
	QPointer<QTcpSocket> m_socket;
	istd::TDelPtr<IRequest> m_requestPtr;

	// Time limits of the connection, it is a child of this object.
	CSocketTimeoutWatcher* m_timeoutWatcherPtr = nullptr;

	CConnectionTimeoutBehavior m_behavior;

	// A request is passed to the handler and its response is not sent to the network yet. The next request is not parsed meanwhile,
	// its data wait in the socket (only for the protocols with the cycle of a request and a response).
	bool m_isRequestInProgress = false;

	// The response of the request is written, but the socket still has unsent data: the request is finished when they are sent.
	bool m_isFinishPending = false;

	// Sender of the streaming responses of the protocol of the connection, it is empty if the protocol has no streaming responses.
	IStreamingResponseSenderPtr m_streamingSenderPtr;
};


} // namespace imthttp


