// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imthttp/CWebSocketRequest.h>


// Qt includes
#include <QtCore/QHash>
#include <QtCore/QUrlQuery>
#include <QtCore/QUuid>
#if QT_CONFIG(ssl)
#include <QtNetwork/QSslSocket>
#endif
#include <QtWebSockets/QWebSocket>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>


namespace imthttp
{


// public methods

CWebSocketRequest::CWebSocketRequest(const IProtocolEngine& engine)
	: m_requestHandlerPtr(nullptr), m_engine(engine)
{
	m_requestId = QUuid::createUuid().toString(QUuid::WithoutBraces).toUtf8();
}


CWebSocketRequest::CWebSocketRequest(const IRequestServlet& handler, const IProtocolEngine& engine)
			:m_state(RS_NON_STARTED),
			m_requestHandlerPtr(&handler),
			m_engine(engine)
{
	m_requestId = QUuid::createUuid().toString(QUuid::WithoutBraces).toUtf8();
}


CWebSocketRequest::~CWebSocketRequest()
{
	for (int index = 0; index < m_requestEventHandlers.count(); index++){
		m_requestEventHandlers[index]->OnRequestDestroyed(this);
	}
}


QByteArrayList CWebSocketRequest::GetHeaders() const
{
	return m_headers.keys();
}


void CWebSocketRequest::SetHeader(const QByteArray& headerId, const QByteArray& headerData)
{
	m_headers.insert(headerId, headerData);
}

QByteArray CWebSocketRequest::GetHeaderValue(const QByteArray& headerType) const
{
	if (m_headers.contains(headerType)){
		return m_headers[headerType];
	}

	return QByteArray();
}


QUrl CWebSocketRequest::GetUrl() const
{
	return m_url;
}


QByteArray CWebSocketRequest::GetClientId() const{
	return m_clientId;
}


QByteArray CWebSocketRequest::GetBody() const
{
	return m_body;
}


QByteArray CWebSocketRequest::GetRequestId() const
{
	return m_requestId;
}


bool CWebSocketRequest::ParseDeviceData(QIODevice& /*device*/)
{
	return false;
}

QHostAddress CWebSocketRequest::GetRemoteAddress() const
{
	return m_remoteAddress;
}


void CWebSocketRequest::SetRemoteAddress(const QHostAddress& remoteAddress)
{
	m_remoteAddress = remoteAddress;
}


void CWebSocketRequest::SetBody(const QByteArray &body)
{
	this->m_body = body;

	static const QHash<QString, MethodType> s_methodTypes = {
		{QStringLiteral("connection_init"), MT_CONNECTION_INIT},
		{QStringLiteral("connection_ack"), MT_CONNECTION_ACK},
		{QStringLiteral("start"), MT_START},
		{QStringLiteral("subscribe"), MT_SUBSCRIBE},
		{QStringLiteral("start_ack"), MT_START_ACK},
		{QStringLiteral("error"), MT_ERROR},
		{QStringLiteral("connection_error"), MT_ERROR},
		{QStringLiteral("connection_terminate"), MT_COMPLETE},
		{QStringLiteral("stop"), MT_STOP},
		{QStringLiteral("unsubscribe"), MT_STOP},
		{QStringLiteral("complete"), MT_STOP},
		{QStringLiteral("data"), MT_DATA},
		{QStringLiteral("next"), MT_DATA},
		{QStringLiteral("query"), MT_QUERY},
		{QStringLiteral("query_data"), MT_QUERY_DATA},
		{QStringLiteral("keep_alive"), MT_KEEP_ALIVE},
		{QStringLiteral("ka"), MT_KEEP_ALIVE},
		{QStringLiteral("ping"), MT_KEEP_ALIVE},
		{QStringLiteral("pong"), MT_KEEP_ALIVE_ACK}
	};

	const QJsonObject object = QJsonDocument::fromJson(body).object();
	m_type = s_methodTypes.value(object.value("type").toString(), MT_UNKNOWN);

	m_queryId = object.value("id").toString().toUtf8();
	m_clientId = object.value("clientid").toString().toUtf8();
}


void CWebSocketRequest::SetRequestHandler(const IRequestServlet* requestHandlerPtr)
{
	if (m_requestHandlerPtr != requestHandlerPtr){
		m_requestHandlerPtr = requestHandlerPtr;
	}
}


CWebSocketRequest::MethodType CWebSocketRequest::GetMethodType() const
{
	return m_type;
}

void CWebSocketRequest::SetMethodType(MethodType methodType)
{
	m_type = methodType;
}


QByteArray CWebSocketRequest::CreateQueryAnswer(const QByteArray& queryId, const QByteArray& payload)
{
	QJsonObject envelope;
	envelope.insert(QStringLiteral("type"), QStringLiteral("query_data"));
	envelope.insert(QStringLiteral("id"), QString::fromUtf8(queryId));

	// The payload can be big: it is added as it is, without parsing it
	QByteArray retVal = QJsonDocument(envelope).toJson(QJsonDocument::Compact);
	retVal.chop(1);
	retVal += QByteArrayLiteral(",\"payload\":");
	retVal += payload.isEmpty() ? QByteArrayLiteral("{}") : payload;
	retVal += '}';

	return retVal;
}


QByteArray CWebSocketRequest::GetQueryId() const
{
	return m_queryId;
}


void CWebSocketRequest::RegisterRequestEventHandler(IRequestEventHandler* requestEventHandler)
{
	Q_ASSERT(requestEventHandler != nullptr);

	m_requestEventHandlers.append(requestEventHandler);
}


QByteArray CWebSocketRequest::GetConnectionId() const
{
	return m_connectionId;
}


void CWebSocketRequest::SetConnectionId(const QByteArray& connectionId)
{
	m_connectionId = connectionId;
}


QString CWebSocketRequest::GetSubprotocol() const
{
	return m_subprotocol;
}


void CWebSocketRequest::SetSubprotocol(const QString& subprotocol)
{
	m_subprotocol = subprotocol;
}


void CWebSocketRequest::SetCommandId(const QByteArray& commandId)
{
	m_commandId = commandId;
}


// reimplemented (IRequest)

bool CWebSocketRequest::IsConnectionPersistent() const
{
	// The WebSocket connection is a persistent channel
	return true;
}


bool CWebSocketRequest::IsResponseBodyOmitted() const
{
	return false;
}


bool CWebSocketRequest::IsChunkedResponseAllowed() const
{
	// The messages are not HTTP requests: there is no HTTP framing of the response
	return false;
}


IRequest::HeadAction CWebSocketRequest::TakeHeadAction(QByteArray& message)
{
	// A WebSocket message has no head that should be answered before the message is received
	message.clear();

	return HA_NONE;
}


IRequest::RequestState CWebSocketRequest::GetState() const
{
	return m_state;
}


QByteArray CWebSocketRequest::GetCommandId() const
{
	return m_commandId;
}


IRequest::CommandParams CWebSocketRequest::GetCommandParams() const
{
	if (m_url.hasQuery()){
		QUrlQuery query(m_url);

		CommandParams params;

		QList<QPair<QString, QString>> items = query.queryItems();
		for (const QPair<QString, QString>& item : items){
			params[item.first.toUtf8()] = item.second.toUtf8();
		}

		return params;
	}

	return CommandParams();
}


// reimplemented (INetworkObject)

const IProtocolEngine& CWebSocketRequest::GetProtocolEngine() const
{
	return m_engine;
}


// reimplemented (istd::IChangeable)

bool CWebSocketRequest::ResetData(CompatibilityMode /*mode*/)
{
	m_body.clear();
	m_headers.clear();
	m_lastHeader.clear();
	m_url.clear();

	m_state = RS_NON_STARTED;
	m_requestHandlerPtr = nullptr;

	return true;
}


} // namespace imthttp


