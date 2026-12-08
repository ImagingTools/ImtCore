// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once
#include <imtmqtt/IMqttMessageSink.h>

namespace imtmqtt
{
// Optional application contract. The receiver MUST commit the event ID and
// its business changes atomically and return SR_ACCEPTED on an already
// committed event. IDs are opaque 16-byte values, unique per delivery event.
// A plain IMqttMessageSink is still supported, but may be called repeatedly
// after an ambiguous failure. This interface is not a distributed transaction.
class IMqttIdempotentMessageSink: virtual public IMqttMessageSink
{
public:
	// Composite sinks override this to reject legacy or incomplete routes.
	// This is a declared capability, not a test of the application's database.
	virtual bool SupportsIdempotentDelivery() const { return true; }
	virtual SinkResult ProcessMessageOnce(const QByteArray& eventId,
		const CMqttClientInfo& clientInfo, const CMqttMessage& message) const = 0;
};
}
