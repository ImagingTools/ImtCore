// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QDateTime>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtauth
{


/**
	Tells whether the server of a connected product is connected to this server over a WebSocket.
	A product is identified by its catalog ID, <ProductId>-<ClientId> for an installation.
*/
class IConnectedProductStatusProvider: virtual public istd::IPolymorphic
{
public:
	/**
		Whether the product holds an authenticated WebSocket connection now.
	*/
	virtual bool IsProductConnected(const QByteArray& productId) const = 0;

	/**
		Time (UTC) the product last connected over a WebSocket since this server started; invalid if never.
	*/
	virtual QDateTime GetLastConnectedAt(const QByteArray& productId) const = 0;
};


} // namespace imtauth
