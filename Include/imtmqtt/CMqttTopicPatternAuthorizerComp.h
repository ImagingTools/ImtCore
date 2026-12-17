// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>

// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtmqtt/IMqttAuthorizer.h>


namespace imtmqtt
{


/**
	Authorizer by topic patterns with the placeholders of the client: "{clientId}" and "{userName}".
	A pattern becomes a topic filter after the placeholders are replaced by the values of the client, for example
	"devices/{userName}/up" for the user "808260117739" gives "devices/808260117739/up".
	- publishing: allowed if the topic name matches one of the publish patterns (CMqttTopicFilter::IsMatch);
	- subscribing: allowed if the requested filter is covered by one of the subscribe patterns. A filter is covered when it
	  is equal to the pattern, or the pattern ends with "/#" and the filter is below its prefix, or the levels of the
	  pattern with '+' accept the levels of the filter; a filter with a wildcard where the pattern has a plain level is not covered.
	A client without a user name has no value for "{userName}": the patterns with it are not used for this client.
	A value with the characters '/', '+' or '#' is not put into a pattern, so that a client cannot widen its rights by
	its client id or user name; the pattern is not used for this client then.
	The component is used from many threads; the patterns are read once when it is created.
*/
class CMqttTopicPatternAuthorizerComp:
			public ilog::CLoggerComponentBase,
			virtual public IMqttAuthorizer
{
public:
	using BaseClass = ilog::CLoggerComponentBase;

	I_BEGIN_COMPONENT(CMqttTopicPatternAuthorizerComp);
		I_REGISTER_INTERFACE(IMqttAuthorizer);
		I_ASSIGN_MULTI_0(m_publishPatternsAttrPtr, "PublishPatterns", "Topic patterns where a client may publish, with the placeholders {clientId} and {userName}", false);
		I_ASSIGN_MULTI_0(m_subscribePatternsAttrPtr, "SubscribePatterns", "Topic patterns that a client may subscribe to, with the placeholders {clientId} and {userName}", false);
	I_END_COMPONENT;

	// reimplemented (imtmqtt::IMqttAuthorizer)
	virtual bool CanPublish(const CMqttClientInfo& clientInfo, const QByteArray& topicName) const override;
	virtual bool CanSubscribe(const CMqttClientInfo& clientInfo, const QByteArray& topicFilter) const override;

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;

private:
	I_MULTIATTR(QByteArray, m_publishPatternsAttrPtr);
	I_MULTIATTR(QByteArray, m_subscribePatternsAttrPtr);

	QByteArrayList m_publishPatterns;
	QByteArrayList m_subscribePatterns;
};


} // namespace imtmqtt

