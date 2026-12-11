// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "ImtMqttPck.h"

#include <icomp/export.h>

namespace ImtMqttPck
{

I_EXPORT_PACKAGE(
	"ImtMqttPck",
	"ImagingTools MQTT broker components",
	IM_PROJECT("\"ImagingTools Core Framework\"") IM_COMPANY("ImagingTools"));

I_EXPORT_COMPONENT(MqttMemorySessionStore, "In-memory MQTT session store", "MQTT Session Store");
I_EXPORT_COMPONENT(MqttPostgresStore, "PostgreSQL MQTT session and retained store", "MQTT PostgreSQL Persistence");
I_EXPORT_COMPONENT(MqttBroker, "MQTT 3.1.1 broker", "MQTT Broker Network");
I_EXPORT_COMPONENT(MqttMemoryRetainedStore, "In-memory retained message store", "MQTT Retained Store");
I_EXPORT_COMPONENT(MqttStaticAuthenticator, "Static MQTT client authenticator", "MQTT Authentication");
I_EXPORT_COMPONENT(MqttTopicPatternAuthorizer, "MQTT topic pattern authorizer", "MQTT Authorization");
I_EXPORT_COMPONENT(MqttTopicRouter, "MQTT topic message router", "MQTT Routing");

} // namespace ImtMqttPck
