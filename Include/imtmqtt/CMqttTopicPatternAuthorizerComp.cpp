// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtmqtt/CMqttTopicPatternAuthorizerComp.h>
#include <imtmqtt/CMqttTopicFilter.h>
#include <imtmqtt/CMqttWireTools.h>

namespace imtmqtt
{
namespace
{

bool SafeValue(const QByteArray& value)
{
	return !value.contains('/') && !value.contains('+') && !value.contains('#') &&
		CMqttWireTools::IsValidUtf8String(value);
}

bool ValidFilter(const QByteArray& filter)
{
	return CMqttTopicFilter::IsValidTopicFilter(filter) && CMqttWireTools::IsValidUtf8String(filter);
}

bool Expand(const QByteArray& pattern, const CMqttClientInfo& client, QByteArray& expanded)
{
	const QByteArray clientToken("{clientId}");
	const QByteArray userToken("{userName}");
	expanded.clear();
	for(qsizetype i = 0; i < pattern.size();){
		if(pattern.mid(i, clientToken.size()) == clientToken){
			if(!SafeValue(client.GetClientId())){
				return false;
			}
			expanded += client.GetClientId();
			i += clientToken.size();
		}
		else if(pattern.mid(i, userToken.size()) == userToken){
			if(!client.HasUserName() || !SafeValue(client.GetUserName())){
				return false;
			}
			expanded += client.GetUserName();
			i += userToken.size();
		}
		else{
			expanded.append(pattern.at(i++));
		}
		if(expanded.size() > CMqttWireTools::s_maxStringLength){
			return false;
		}
	}
	return ValidFilter(expanded);
}

// A conservative subset test: never approve a filter that can select a topic
// outside the allowed pattern (including the special root '$' namespace).
bool Covers(const QByteArray& pattern, const QByteArray& requested)
{
	if(pattern == requested){
		return true;
	}
	if((pattern.startsWith('+') || pattern.startsWith('#')) && requested.startsWith('$')){
		return false;
	}
	const auto allowed = pattern.split('/');
	const auto filter = requested.split('/');
	for(qsizetype i = 0; i < allowed.size(); ++i){
		const auto& level = allowed.at(i);
		if(level == "#"){
			return true;
		}
		if(i >= filter.size()){
			return false;
		}
		const auto& candidate = filter.at(i);
		if(candidate == "#"){
			return false;
		}
		if(level != "+" && level != candidate){
			return false;
		}
	}
	return allowed.size() == filter.size();
}

} // namespace

void CMqttTopicPatternAuthorizerComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();
	m_publishPatterns.clear();
	m_subscribePatterns.clear();
	CMqttClientInfo sample;
	sample.SetClientId("client");
	sample.SetUserName("user");
	QByteArray expanded;
	for(int i = 0; i < m_publishPatternsAttrPtr.GetCount(); ++i){
		const QByteArray pattern = m_publishPatternsAttrPtr[i];
		if(Expand(pattern, sample, expanded)){
			m_publishPatterns.append(pattern);
		}
		else{
			SendWarningMessage(0, QStringLiteral("Invalid MQTT publish pattern %1").arg(i));
		}
	}
	for(int i = 0; i < m_subscribePatternsAttrPtr.GetCount(); ++i){
		const QByteArray pattern = m_subscribePatternsAttrPtr[i];
		if(Expand(pattern, sample, expanded)){
			m_subscribePatterns.append(pattern);
		}
		else{
			SendWarningMessage(0, QStringLiteral("Invalid MQTT subscribe pattern %1").arg(i));
		}
	}
}

bool CMqttTopicPatternAuthorizerComp::CanPublish(const CMqttClientInfo& clientInfo, const QByteArray& topicName) const
{
	if(!CMqttTopicFilter::IsValidTopicName(topicName) || !CMqttWireTools::IsValidUtf8String(topicName)){
		return false;
	}
	QByteArray expanded;
	for(const auto& pattern : m_publishPatterns){
		if(Expand(pattern, clientInfo, expanded) && CMqttTopicFilter::IsMatch(expanded, topicName)){
			return true;
		}
	}
	return false;
}

bool CMqttTopicPatternAuthorizerComp::CanSubscribe(const CMqttClientInfo& clientInfo, const QByteArray& topicFilter) const
{
	if(!ValidFilter(topicFilter)){
		return false;
	}
	QByteArray expanded;
	for(const auto& pattern : m_subscribePatterns){
		if(Expand(pattern, clientInfo, expanded) && Covers(expanded, topicFilter)){
			return true;
		}
	}
	return false;
}

} // namespace imtmqtt
