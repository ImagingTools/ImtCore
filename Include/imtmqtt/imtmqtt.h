// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


/**
	\namespace imtmqtt
	\brief MQTT broker.

	The module implements an MQTT broker on Qt Network only, without third-party MQTT code.
	The broker knows nothing of the application: the application plugs in through the interfaces
	IMqttAuthenticator, IMqttAuthorizer, IMqttMessageSink and IMqttRetainedStore, and publishes its own messages
	through IMqttPublisher.

	Layers, each one uses only the layers below it:
	- packets and codec: CMqttPacket and its subclasses, CMqttWireTools, IMqttPacketCodec, CMqttPacketCodec311,
	  CMqttStreamFramer. No network, no threads;
	- topics: CMqttTopicFilter, CMqttSubscriptionTree;
	- sessions: CMqttSession;
	- transport: CMqttListener, CMqttWorkerThread, CMqttConnection;
	- broker: CMqttBroker and the component CMqttBrokerComp.

	The protocol level is chosen in one place: CMqttConnection takes it from the CONNECT packet and picks the codec.
	The rest of the broker works with the packet classes, which do not depend on the protocol level.

	Supported: MQTT 3.1.1 (OASIS Standard, 29 October 2014). MQTT 5.0 is planned as a second codec.
	The design and the contracts of the classes are described in Docs/Mqtt.
*/
namespace imtmqtt
{
}

