// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

#include <imtmqtt/CMqttBrokerComp.h>
#include <imtmqtt/CMqttMemorySessionStoreComp.h>
#include <imtmqtt/CMqttPostgresStoreComp.h>
#include <imtmqtt/CMqttMemoryRetainedStoreComp.h>
#include <imtmqtt/CMqttStaticAuthenticatorComp.h>
#include <imtmqtt/CMqttTopicPatternAuthorizerComp.h>
#include <imtmqtt/CMqttTopicRouterComp.h>

namespace ImtMqttPck
{

using MqttMemorySessionStore = imtmqtt::CMqttMemorySessionStoreComp;
using MqttPostgresStore = imtmqtt::CMqttPostgresStoreComp;
using MqttBroker = imtmqtt::CMqttBrokerComp;
using MqttMemoryRetainedStore = imtmqtt::CMqttMemoryRetainedStoreComp;
using MqttStaticAuthenticator = imtmqtt::CMqttStaticAuthenticatorComp;
using MqttTopicPatternAuthorizer = imtmqtt::CMqttTopicPatternAuthorizerComp;
using MqttTopicRouter = imtmqtt::CMqttTopicRouterComp;

} // namespace ImtMqttPck
