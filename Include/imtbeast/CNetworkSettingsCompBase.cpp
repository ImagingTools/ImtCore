// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtbeast/CNetworkSettingsCompBase.h>


namespace imtbeast
{


namespace
{


constexpr int s_defaultMessageThreads = 32;


} // namespace


// protected methods

NetworkSettings CNetworkSettingsCompBase::GetNetworkSettings() const
{
	NetworkSettings settings;
	settings.networkThreads = GetCheckedValue(*m_networkThreadsAttrPtr, 1, settings.networkThreads, "NetworkThreads");
	settings.httpThreads = GetCheckedValue(*m_httpThreadsAttrPtr, 1, settings.httpThreads, "HttpThreads");
	settings.bodyThreads = GetCheckedValue(*m_bodyThreadsAttrPtr, 1, settings.bodyThreads, "BodyThreads");
	settings.connectionsLimit = GetCheckedValue(*m_connectionsLimitAttrPtr, 1, settings.connectionsLimit, "ConnectionsLimit");
	settings.maxMessageSize = GetCheckedValue(*m_maxMessageSizeAttrPtr, 1, settings.maxMessageSize, "MaxMessageSize");
	settings.sendQueueLimit = GetCheckedValue(*m_sendQueueLimitAttrPtr, 1, settings.sendQueueLimit, "SendQueueLimit");
	settings.requestInactivityMs = GetCheckedValue(*m_requestInactivityTimeoutAttrPtr, 0, settings.requestInactivityMs, "RequestInactivityTimeoutMs");
	settings.keepAliveMs = GetCheckedValue(*m_keepAliveTimeoutAttrPtr, 0, settings.keepAliveMs, "KeepAliveTimeoutMs");
	settings.requestProcessingMs = GetCheckedValue(*m_requestProcessingTimeoutAttrPtr, 0, settings.requestProcessingMs, "RequestProcessingTimeoutMs");
	settings.isCompressionEnabled = *m_compressionAttrPtr;

	for (int index = 0; index < m_allowedOriginsAttrPtr.GetCount(); ++index){
		settings.allowedOrigins.append(m_allowedOriginsAttrPtr[index]);
	}

	return settings;
}


int CNetworkSettingsCompBase::GetMessageThreads() const
{
	return GetCheckedValue(*m_messageThreadsAttrPtr, 1, s_defaultMessageThreads, "MessageThreads");
}


// private methods

int CNetworkSettingsCompBase::GetCheckedValue(int value, int minimum, qint64 defaultValue, const char* attributeId) const
{
	if (value >= minimum){
		return value;
	}

	SendErrorMessage(0, QStringLiteral("The attribute '%1' of the server for HTTP and WebSocket cannot be %2, the default %3 is used")
				.arg(QLatin1String(attributeId)).arg(value).arg(defaultValue));

	return int(defaultValue);
}


} // namespace imtbeast


