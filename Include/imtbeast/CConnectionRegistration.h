// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QtGlobal>

// ImtCore includes
#include <imtbeast/imtbeast.h>
#include <imtbeast/IConnection.h>


namespace imtbeast
{


class CNetworkContext;


/**
	The place of a connection in the list of the network. It is passed on when HTTP becomes WebSocket, and leaves the list with the last
	of them.
*/
class CConnectionRegistration
{
public:
	CConnectionRegistration(CNetworkContext& networkContext, ConnectionId connectionId);
	~CConnectionRegistration();

	ConnectionId GetId() const;
	void SetConnection(const ConnectionPtr& connectionPtr);

private:
	Q_DISABLE_COPY(CConnectionRegistration)

	CNetworkContext& m_networkContext;
	const ConnectionId m_connectionId;
};

typedef std::unique_ptr<CConnectionRegistration> ConnectionRegistrationPtr;


} // namespace imtbeast


