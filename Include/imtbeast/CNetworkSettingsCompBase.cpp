// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtbeast/CNetworkSettingsCompBase.h>


namespace imtbeast
{


// protected methods

NetworkSettings CNetworkSettingsCompBase::GetNetworkSettings() const
{
	NetworkSettings settings;
	settings.networkThreads = *m_networkThreadsAttrPtr;
	settings.httpThreads = *m_httpThreadsAttrPtr;
	settings.bodyThreads = *m_bodyThreadsAttrPtr;
	settings.connectionsLimit = *m_connectionsLimitAttrPtr;
	settings.maxMessageSize = *m_maxMessageSizeAttrPtr;
	settings.sendQueueLimit = *m_sendQueueLimitAttrPtr;
	settings.requestInactivityMs = *m_requestInactivityTimeoutAttrPtr;
	settings.keepAliveMs = *m_keepAliveTimeoutAttrPtr;
	settings.requestProcessingMs = *m_requestProcessingTimeoutAttrPtr;
	settings.isCompressionEnabled = *m_compressionAttrPtr;

	for (int index = 0; index < m_allowedOriginsAttrPtr.GetCount(); ++index){
		settings.allowedOrigins.append(m_allowedOriginsAttrPtr[index]);
	}

	return settings;
}


int CNetworkSettingsCompBase::GetMessageThreads() const
{
	return qMax(1, *m_messageThreadsAttrPtr);
}


} // namespace imtbeast


