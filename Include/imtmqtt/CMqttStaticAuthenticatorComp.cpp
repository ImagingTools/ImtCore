// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtmqtt/CMqttStaticAuthenticatorComp.h>
#include <imtmqtt/CMqttWireTools.h>
#include <QtCore/QCryptographicHash>
#include <QtCore/QSet>

namespace imtmqtt
{
namespace
{

bool IsHexHash(const QByteArray& text)
{
	if(text.size() != 64){
		return false;
	}
	for(char c : text){
		if(!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))){
			return false;
		}
	}
	return true;
}

bool EqualHash(const QByteArray& first, const QByteArray& second)
{
	if(first.size() != 32 || second.size() != 32){
		return false;
	}
	unsigned int diff = 0;
	for(int i = 0; i < 32; ++i){
		diff |= static_cast<unsigned int>(static_cast<quint8>(first.at(i)) ^ static_cast<quint8>(second.at(i)));
	}
	return diff == 0;
}

} // namespace

void CMqttStaticAuthenticatorComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();
	m_passwordHashes.clear();
	QSet<QByteArray> seen;
	const int users = m_userNamesAttrPtr.GetCount();
	const int hashes = m_passwordHashesAttrPtr.GetCount();
	if(users != hashes){
		SendWarningMessage(0, QStringLiteral("MQTT authenticator user and hash counts differ"));
	}
	for(int i = 0; i < users; ++i){
		const QByteArray user = m_userNamesAttrPtr[i];
		if(seen.contains(user)){
			m_passwordHashes.remove(user);
			SendWarningMessage(0, QStringLiteral("Duplicate MQTT authenticator user at entry %1").arg(i));
			continue;
		}
		seen.insert(user);
		if(i >= hashes || !CMqttWireTools::IsValidUtf8String(user)){
			SendWarningMessage(0, QStringLiteral("Invalid MQTT authenticator entry %1").arg(i));
			continue;
		}
		const QByteArray hash = m_passwordHashesAttrPtr[i];
		if(!IsHexHash(hash)){
			SendWarningMessage(0, QStringLiteral("Invalid MQTT password hash at entry %1").arg(i));
			continue;
		}
		m_passwordHashes.insert(user, QByteArray::fromHex(hash));
	}
}

IMqttAuthenticator::AuthResult CMqttStaticAuthenticatorComp::Authenticate(const CMqttClientInfo& clientInfo, bool hasPassword, const QByteArray& password) const
{
	if(!clientInfo.HasUserName()){
		SendWarningMessage(0, QStringLiteral("MQTT authentication rejected: missing user name"));
		return AR_BAD_CREDENTIALS;
	}
	if(!hasPassword){
		SendWarningMessage(0, QStringLiteral("MQTT authentication rejected: missing password"));
		return AR_BAD_CREDENTIALS;
	}
	const auto it = m_passwordHashes.constFind(clientInfo.GetUserName());
	const QByteArray actual = QCryptographicHash::hash(password, QCryptographicHash::Sha256);
	if(it == m_passwordHashes.cend()){
		SendWarningMessage(0, QStringLiteral("MQTT authentication rejected: unknown user"));
		return AR_BAD_CREDENTIALS;
	}
	if(!EqualHash(actual, it.value())){
		SendWarningMessage(0, QStringLiteral("MQTT authentication rejected: incorrect password"));
		return AR_BAD_CREDENTIALS;
	}
	return AR_ACCEPTED;
}

} // namespace imtmqtt
