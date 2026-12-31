// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
// First: the keywords of Qt are macros
#include <imtbeast/NetworkTypes.h>

#include <imtbeast/CConnectionRegistration.h>


// ImtCore includes
#include <imtbeast/CNetworkContext.h>


namespace imtbeast
{


// public methods

CConnectionRegistration::CConnectionRegistration(CNetworkContext& networkContext, ConnectionId connectionId)
	:m_networkContext(networkContext),
	m_connectionId(connectionId)
{
}


CConnectionRegistration::~CConnectionRegistration()
{
	m_networkContext.RemoveConnection(m_connectionId);
}


ConnectionId CConnectionRegistration::GetId() const
{
	return m_connectionId;
}


void CConnectionRegistration::SetConnection(const ConnectionPtr& connectionPtr)
{
	m_networkContext.SetConnection(m_connectionId, connectionPtr);
}


} // namespace imtbeast


