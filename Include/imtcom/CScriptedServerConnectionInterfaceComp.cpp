// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtcom/CScriptedServerConnectionInterfaceComp.h>


// Qt includes
#include <QtCore/QJsonObject>
#include <QtCore/QUrl>

// ACF includes
#include <istd/CChangeNotifier.h>


namespace imtcom
{


namespace
{


// Parameters of the group of the schema
const QByteArray s_hostId = QByteArrayLiteral("Host");
const QByteArray s_httpPortId = QByteArrayLiteral("HttpPort");
const QByteArray s_webSocketPortId = QByteArrayLiteral("WebSocketPort");


} // namespace


// reimplemented (imtcom::IServerConnectionInterface)

int CScriptedServerConnectionInterfaceComp::GetConnectionFlags() const
{
	int flags = 0;
	{
		QMutexLocker locker(&m_valuesMutex);

		flags = BaseClass2::GetConnectionFlags();
	}

	if (m_sslEnabledCompPtr.IsValid()){
		return WithSecureMode(flags, m_sslEnabledCompPtr->IsEnabled());
	}

	return flags;
}


void CScriptedServerConnectionInterfaceComp::SetConnectionFlags(int connectionFlags)
{
	{
		QMutexLocker locker(&m_valuesMutex);

		if (m_connectionFlags == connectionFlags){
			return;
		}
	}

	// The observers are notified after the lock
	istd::CChangeNotifier notifier(this);

	QMutexLocker locker(&m_valuesMutex);

	m_connectionFlags = connectionFlags;
}


QString CScriptedServerConnectionInterfaceComp::GetHost() const
{
	TakeUnreadSettingsValue();

	QMutexLocker locker(&m_valuesMutex);

	return BaseClass2::GetHost();
}


void CScriptedServerConnectionInterfaceComp::SetHost(const QString& host)
{
	// The settings notify the change, OnSettingsValueChanged takes it
	SetSettingsValueAt(s_hostId, QJsonValue(host));
}


int CScriptedServerConnectionInterfaceComp::GetPort(ProtocolType protocol) const
{
	TakeUnreadSettingsValue();

	QMutexLocker locker(&m_valuesMutex);

	return BaseClass2::GetPort(protocol);
}


void CScriptedServerConnectionInterfaceComp::SetPort(ProtocolType protocol, int port)
{
	const QByteArray portId = GetPortId(protocol);
	if (!portId.isEmpty() && GetSupportedProtocols().contains(protocol)){
		SetSettingsValueAt(portId, QJsonValue(port));

		return;
	}

	{
		QMutexLocker locker(&m_valuesMutex);

		if (!m_interfaceMap.contains(protocol) || (m_interfaceMap.value(protocol) == port)){
			return;
		}
	}

	istd::CChangeNotifier notifier(this);

	QMutexLocker locker(&m_valuesMutex);

	m_interfaceMap[protocol] = port;
}


IServerConnectionInterface::ProtocolTypes CScriptedServerConnectionInterfaceComp::GetSupportedProtocols() const
{
	QMutexLocker locker(&m_valuesMutex);

	return BaseClass2::GetSupportedProtocols();
}


bool CScriptedServerConnectionInterfaceComp::GetUrl(ProtocolType protocol, QUrl& url) const
{
	TakeUnreadSettingsValue();

	QMutexLocker locker(&m_valuesMutex);

	return BaseClass2::GetUrl(protocol, url);
}


QString CScriptedServerConnectionInterfaceComp::GetPath(ProtocolType protocol) const
{
	QMutexLocker locker(&m_valuesMutex);

	return BaseClass2::GetPath(protocol);
}


void CScriptedServerConnectionInterfaceComp::SetPath(ProtocolType protocol, const QString& path)
{
	{
		QMutexLocker locker(&m_valuesMutex);

		if (m_pathMap.value(protocol) == path){
			return;
		}
	}

	istd::CChangeNotifier notifier(this);

	QMutexLocker locker(&m_valuesMutex);

	if (path.isEmpty()){
		m_pathMap.remove(protocol);
	}
	else{
		m_pathMap[protocol] = path;
	}
}


// reimplemented (iser::ISerializable)

bool CScriptedServerConnectionInterfaceComp::Serialize(iser::IArchive& archive)
{
	if (archive.IsStoring()){
		// The current values, as CServerConnectionInterfaceParamComp writes them
		CServerConnectionInterfaceParam current;
		TakeSnapshot(current);

		return current.Serialize(archive);
	}

	// Read and ignored: the values are those of the settings
	CServerConnectionInterfaceParam legacy;
	for (ProtocolType protocol : GetSupportedProtocols()){
		legacy.RegisterProtocol(protocol);
	}

	return legacy.Serialize(archive);
}


// reimplemented (istd::IChangeable)

bool CScriptedServerConnectionInterfaceComp::CopyFrom(const IChangeable& object, CompatibilityMode /*mode*/)
{
	const IServerConnectionInterface* sourcePtr = dynamic_cast<const IServerConnectionInterface*>(&object);
	if (sourcePtr == nullptr){
		return false;
	}

	bool retVal = true;
	if (sourcePtr->GetHost() != GetHost()){
		retVal = SetSettingsValueAt(s_hostId, QJsonValue(sourcePtr->GetHost())) && retVal;
	}

	const ProtocolTypes sourceProtocols = sourcePtr->GetSupportedProtocols();
	for (ProtocolType protocol : GetSupportedProtocols()){
		if (!sourceProtocols.contains(protocol)){
			continue;
		}

		const int port = sourcePtr->GetPort(protocol);
		if (port != GetPort(protocol)){
			const QByteArray portId = GetPortId(protocol);
			if (portId.isEmpty()){
				SetPort(protocol, port);
			}
			else{
				retVal = SetSettingsValueAt(portId, QJsonValue(port)) && retVal;
			}
		}

		SetPath(protocol, sourcePtr->GetPath(protocol));
	}

	// Without ExternalEnableSSL the flags are those of the source
	if (!m_sslEnabledCompPtr.IsValid()){
		SetConnectionFlags(sourcePtr->GetConnectionFlags());
	}

	return retVal;
}


bool CScriptedServerConnectionInterfaceComp::IsEqual(const IChangeable& object) const
{
	CServerConnectionInterfaceParam current;
	TakeSnapshot(current);

	return current.IsEqual(object);
}


istd::IChangeableUniquePtr CScriptedServerConnectionInterfaceComp::CloneMe(CompatibilityMode /*mode*/) const
{
	// A copy of the current values
	CServerConnectionInterfaceParam* clonePtr = new CServerConnectionInterfaceParam;
	TakeSnapshot(*clonePtr);

	return istd::IChangeableUniquePtr(clonePtr);
}


bool CScriptedServerConnectionInterfaceComp::ResetData(CompatibilityMode /*mode*/)
{
	// The settings keep the values; they are reset there
	return false;
}


// protected methods

QByteArray CScriptedServerConnectionInterfaceComp::GetPortId(ProtocolType protocol)
{
	switch (protocol){
	case PT_HTTP:
		return s_httpPortId;
	case PT_WEBSOCKET:
		return s_webSocketPortId;
	default:
		return QByteArray();
	}
}


void CScriptedServerConnectionInterfaceComp::TakeSnapshot(CServerConnectionInterfaceParam& snapshot) const
{
	TakeUnreadSettingsValue();

	QMutexLocker locker(&m_valuesMutex);

	// CopyFrom of CServerConnectionInterfaceParam takes the members; the flags as given, with ExternalEnableSSL
	snapshot.CopyFrom(*this);
	snapshot.SetConnectionFlags(GetConnectionFlags());
}


void CScriptedServerConnectionInterfaceComp::TakeValues(const QJsonValue& group)
{
	const QJsonObject values = group.toObject();
	const bool isAvailable = group.isObject();

	QMutexLocker locker(&m_valuesMutex);

	m_host = isAvailable ? values.value(QString::fromUtf8(s_hostId)).toString() : *m_defaultHostAttrPtr;

	if (m_interfaceMap.contains(PT_HTTP)){
		m_interfaceMap[PT_HTTP] = isAvailable ? values.value(QString::fromUtf8(s_httpPortId)).toInt() : *m_defaultHttpPortAttrPtr;
	}

	if (m_interfaceMap.contains(PT_WEBSOCKET)){
		m_interfaceMap[PT_WEBSOCKET] = isAvailable ? values.value(QString::fromUtf8(s_webSocketPortId)).toInt() : *m_defaultWebSocketPortAttrPtr;
	}
}


// reimplemented (imtsettings::CScriptedParamCompBase)

void CScriptedServerConnectionInterfaceComp::OnSettingsValueChanged(const QJsonValue& value)
{
	TakeValues(value);
}


// reimplemented (icomp::CComponentBase)

void CScriptedServerConnectionInterfaceComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	{
		QMutexLocker locker(&m_valuesMutex);

		// Without notifications: nobody observes it yet
		if (m_defaultHttpPortAttrPtr.IsValid()){
			m_interfaceMap[PT_HTTP] = *m_defaultHttpPortAttrPtr;
		}

		if (m_defaultWebSocketPortAttrPtr.IsValid()){
			m_interfaceMap[PT_WEBSOCKET] = *m_defaultWebSocketPortAttrPtr;
		}
	}

	TakeValues(GetSettingsValue());
}


} // namespace imtcom


