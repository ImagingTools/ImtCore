// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <ibase/TRuntimeStatusHanderCompWrap.h>
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtbeast/CNetworkServer.h>


namespace imtbeast
{


/**
	Limits and threads of the network as attributes of a component.

	They are apart from the attributes of the server: MSVC takes only 32 of them in one component (C2603, the option
	/Zc:threadSafeInit- of ACF).
*/
class CNetworkSettingsCompBase: public ibase::TRuntimeStatusHanderCompWrap<ilog::CLoggerComponentBase>
{
public:
	typedef ibase::TRuntimeStatusHanderCompWrap<ilog::CLoggerComponentBase> BaseClass;

	I_BEGIN_BASE_COMPONENT(CNetworkSettingsCompBase);
		I_ASSIGN_MULTI_0(m_allowedOriginsAttrPtr, "AllowedOrigins", "Sites (scheme, host and port, as in the header Origin) whose pages may open a WebSocket. Empty: all", false);
		I_ASSIGN(m_networkThreadsAttrPtr, "NetworkThreads", "Threads of the network, for all connections together", true, 4);
		I_ASSIGN(m_httpThreadsAttrPtr, "HttpThreads", "Threads that receive the HTTP requests for the handler", true, 8);
		I_ASSIGN(m_bodyThreadsAttrPtr, "BodyThreads", "Threads that read the bodies of the streamed responses, for example files", true, 8);
		I_ASSIGN(m_messageThreadsAttrPtr, "MessageThreads", "Threads that process the WebSocket messages, for all clients together. The messages of one client are processed one at a time", true, 32);
		I_ASSIGN(m_connectionsLimitAttrPtr, "ConnectionsLimit", "Limit of the open connections, the next ones are closed at once", true, 10000);
		I_ASSIGN(m_maxMessageSizeAttrPtr, "MaxMessageSize", "Limit of a received WebSocket message in bytes", true, 16777216);
		I_ASSIGN(m_sendQueueLimitAttrPtr, "SendQueueLimit", "Limit of the data in bytes that wait for a WebSocket client behind the message that is being sent, a client over it is disconnected", true, 16777216);
		I_ASSIGN(m_requestInactivityTimeoutAttrPtr, "RequestInactivityTimeoutMs", "Time in milliseconds without any data while the body of a request is received or a response is sent. 0 - no limit", true, 30000);
		I_ASSIGN(m_keepAliveTimeoutAttrPtr, "KeepAliveTimeoutMs", "Time in milliseconds to receive the head of the next HTTP request, before the first request and between the requests. 0 - no limit", true, 15000);
		I_ASSIGN(m_requestProcessingTimeoutAttrPtr, "RequestProcessingTimeoutMs", "Time in milliseconds that a handler can work on an HTTP request, then the client gets 503. 0 - no limit", true, 0);
		I_ASSIGN(m_compressionAttrPtr, "WebSocketCompression", "Compress the WebSocket messages for the clients that support it, as the browsers do. Such a client takes about 40 KB more memory. Not to be used with a Boost older than 1.81 (CVE-2018-25032)", true, false);
	I_END_COMPONENT;

protected:
	NetworkSettings GetNetworkSettings() const;
	int GetMessageThreads() const;

private:
	/** Get the value of an attribute, or the default with a message in the log if it is less than the minimum. */
	int GetCheckedValue(int value, int minimum, qint64 defaultValue, const char* attributeId) const;

private:
	I_MULTIATTR(QByteArray, m_allowedOriginsAttrPtr);
	I_ATTR(int, m_networkThreadsAttrPtr);
	I_ATTR(int, m_httpThreadsAttrPtr);
	I_ATTR(int, m_bodyThreadsAttrPtr);
	I_ATTR(int, m_messageThreadsAttrPtr);
	I_ATTR(int, m_connectionsLimitAttrPtr);
	I_ATTR(int, m_maxMessageSizeAttrPtr);
	I_ATTR(int, m_sendQueueLimitAttrPtr);
	I_ATTR(int, m_requestInactivityTimeoutAttrPtr);
	I_ATTR(int, m_keepAliveTimeoutAttrPtr);
	I_ATTR(int, m_requestProcessingTimeoutAttrPtr);
	I_ATTR(bool, m_compressionAttrPtr);
};


} // namespace imtbeast


