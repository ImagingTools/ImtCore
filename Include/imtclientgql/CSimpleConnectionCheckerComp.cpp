// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtclientgql/CSimpleConnectionCheckerComp.h>


namespace imtclientgql
{


// public methods
CSimpleConnectionCheckerComp::CSimpleConnectionCheckerComp() : m_status(CS_UNKNOWN)
{
}

// reimplemented (imtcom::IConnectionStatusProvider)

imtcom::IConnectionStatusProvider::ConnectionStatus CSimpleConnectionCheckerComp::GetConnectionStatus() const
{
	return imtcom::IConnectionStatusProvider::ConnectionStatus::CS_DISCONNECTED;
}


} // namespace imtclientgql


