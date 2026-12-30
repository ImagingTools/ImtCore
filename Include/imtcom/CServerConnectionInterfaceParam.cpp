// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtcom/CServerConnectionInterfaceParam.h>


// Qt includes
#include <QtCore/QUrl>

// ACF includes
#include <istd/TDelPtr.h>
#include <istd/CChangeNotifier.h>
#include <iser/IArchive.h>
#include <iser/CArchiveTag.h>
#include <iser/CPrimitiveTypesSerializer.h>


namespace imtcom
{


CServerConnectionInterfaceParam::CServerConnectionInterfaceParam()
{
}


void CServerConnectionInterfaceParam::RegisterProtocol(ProtocolType protocol)
{
	if (m_isSinglePort && (protocol == PT_WEBSOCKET)){
		return;
	}

	if (!m_interfaceMap.contains(protocol)){
		istd::CChangeNotifier changeNotifier(this);

		m_interfaceMap[protocol] = -1;
	}
}


bool CServerConnectionInterfaceParam::IsSinglePort() const
{
	return m_isSinglePort;
}


void CServerConnectionInterfaceParam::SetSinglePort(bool isSinglePort)
{
	if (m_isSinglePort != isSinglePort){
		istd::CChangeNotifier changeNotifier(this);

		m_isSinglePort = isSinglePort;

		RemoveIgnoredPort();
	}
}


// reimplemented (imtcom::IServerConnectionInterface)

int CServerConnectionInterfaceParam::GetConnectionFlags() const
{
	return m_connectionFlags;
}


void CServerConnectionInterfaceParam::SetConnectionFlags(int connectionFlags)
{
	if (m_connectionFlags != connectionFlags){
		istd::CChangeNotifier changeNotifier(this);

		m_connectionFlags = connectionFlags;
	}
}


QString CServerConnectionInterfaceParam::GetHost() const
{
	return m_host;
}


void CServerConnectionInterfaceParam::SetHost(const QString& host)
{
	if (m_host != host){
		istd::CChangeNotifier changeNotifier(this);

		m_host = host;
	}
}


QString CServerConnectionInterfaceParam::GetPath(ProtocolType protocol) const
{
	return m_pathMap.value(protocol);
}


void CServerConnectionInterfaceParam::SetPath(ProtocolType protocol, const QString& path)
{
	if (m_pathMap.value(protocol) != path){
		istd::CChangeNotifier changeNotifier(this);

		if (path.isEmpty()){
			m_pathMap.remove(protocol);
		}
		else{
			m_pathMap[protocol] = path;
		}
	}
}


int CServerConnectionInterfaceParam::GetPort(ProtocolType protocol) const
{
	if (m_isSinglePort && (protocol == PT_WEBSOCKET)){
		protocol = PT_HTTP;
	}

	return m_interfaceMap.value(protocol, -1);
}


void CServerConnectionInterfaceParam::SetPort(ProtocolType protocol, int port)
{
	if (m_isSinglePort && (protocol == PT_WEBSOCKET)){
		return;
	}

	if (m_interfaceMap.contains(protocol)){
		istd::CChangeNotifier changeNotifier(this);

		m_interfaceMap[protocol] = port;
	}
	else{
		Q_ASSERT_X(false, "CServerConnectionInterfaceParam::SetPort", "Protocol was not registered");
	}
}


IServerConnectionInterface::ProtocolTypes CServerConnectionInterfaceParam::GetSupportedProtocols() const
{
	return m_interfaceMap.keys();
}


bool CServerConnectionInterfaceParam::GetUrl(ProtocolType protocol, QUrl& url) const
{
	int port = GetPort(protocol);

	QString scheme;
	switch (protocol){
	case PT_HTTP:
		scheme = GetConnectionFlags() & CF_SECURE ? "https" : "http";
		break;
	case PT_WEBSOCKET:
		scheme = GetConnectionFlags() & CF_SECURE ? "wss" : "ws";
		break;
	case PT_FILE:
		scheme = "file";
		break;
	default:
		Q_ASSERT_X(false, "CServerConnectionInterfaceParam::GetUrl", "Unsupported protocol");

		break;
	}

	url.setScheme(scheme);
	url.setHost(m_host);
	url.setPort(port);
	const QString path = GetPath(protocol);
	if (!path.isEmpty()){
		int queryStart = path.indexOf('?');
		if (queryStart != -1) {
			url.setPath(path.left(queryStart));
			url.setQuery(path.mid(queryStart + 1));
		} else {
			url.setPath(path);
		}
	}

	return url.isValid();
}


// reimplemented (iser::ISerializable)

bool CServerConnectionInterfaceParam::Serialize(iser::IArchive& archive)
{
	istd::CChangeNotifier notifier(archive.IsStoring() ? nullptr : this);

	bool retVal = true;

	static iser::CArchiveTag hostTag("Host", "Name of the host");
	retVal = retVal && archive.BeginTag(hostTag);
	retVal = retVal && archive.Process(m_host);
	retVal = retVal && archive.EndTag(hostTag);

	static iser::CArchiveTag connectionFlagsTag("ConnectionFlags", "Connection settings");
	retVal = retVal && archive.BeginTag(connectionFlagsTag);
	retVal = retVal && I_SERIALIZE_FLAG(ConnectionFlags, archive, m_connectionFlags);
	retVal = retVal && archive.EndTag(connectionFlagsTag);

	auto keySerializer = [](iser::IArchive& archive, ProtocolType& protocolType){
		return iser::CPrimitiveTypesSerializer::SerializeEnum<ProtocolType, IServerConnectionInterface::ToString, IServerConnectionInterface::FromString>(archive, protocolType);
	};

	// When storing, serialize snapshots. Agent reconnect can re-enter AutoPersistence
	// (StoreObject) from nested GQL event loops while another SyncServiceInMirror is
	// still filling connection maps — concurrent QMap mutation during
	// SerializeAssociativeContainer iteration crashes in MSVC tree iterators.
	if (archive.IsStoring()){
		InterfaceMap interfacesCopy = m_interfaceMap;
		PathMap pathsCopy = m_pathMap;

		retVal = retVal && iser::CPrimitiveTypesSerializer::SerializeAssociativeContainer<InterfaceMap, ProtocolType>(
					archive,
					interfacesCopy,
					keySerializer,
					"Interfaces",
					"Interface",
					"Protocol",
					"Port",
					"List of interfaces");

		retVal = retVal && iser::CPrimitiveTypesSerializer::SerializeAssociativeContainer<PathMap, ProtocolType>(
					archive,
					pathsCopy,
					keySerializer,
					"Paths",
					"Path",
					"Protocol",
					"Value",
					"List of URL paths per protocol");
	}
	else{
		retVal = retVal && iser::CPrimitiveTypesSerializer::SerializeAssociativeContainer<InterfaceMap, ProtocolType>(
					archive,
					m_interfaceMap,
					keySerializer,
					"Interfaces",
					"Interface",
					"Protocol",
					"Port",
					"List of interfaces");

		retVal = retVal && iser::CPrimitiveTypesSerializer::SerializeAssociativeContainer<PathMap, ProtocolType>(
					archive,
					m_pathMap,
					keySerializer,
					"Paths",
					"Path",
					"Protocol",
					"Value",
					"List of URL paths per protocol");

		RemoveIgnoredPort();
	}

	return retVal;
}


// reimplemented (istd::IChangeable)

int CServerConnectionInterfaceParam::GetSupportedOperations() const
{
	return SO_COPY | SO_CLONE | SO_RESET | SO_COMPARE;
}


bool CServerConnectionInterfaceParam::CopyFrom(const IChangeable& object, CompatibilityMode /*mode*/)
{
	const CServerConnectionInterfaceParam* sourcePtr = dynamic_cast<const CServerConnectionInterfaceParam*>(&object);
	if (sourcePtr != NULL){
		istd::CChangeNotifier changeNotifier(this);

		m_interfaceMap = sourcePtr->m_interfaceMap;
		RemoveIgnoredPort();
		m_pathMap = sourcePtr->m_pathMap;
		m_connectionFlags = sourcePtr->m_connectionFlags;
		m_host = sourcePtr->m_host;

		return true;
	}

	return false;
}


bool CServerConnectionInterfaceParam::IsEqual(const IChangeable& object) const
{
	const CServerConnectionInterfaceParam* sourcePtr = dynamic_cast<const CServerConnectionInterfaceParam*>(&object);
	if (sourcePtr != NULL){
		bool retVal = m_interfaceMap == sourcePtr->m_interfaceMap;
		retVal = retVal && m_pathMap == sourcePtr->m_pathMap;
		retVal = retVal && m_connectionFlags == sourcePtr->m_connectionFlags;
		retVal = retVal && m_host == sourcePtr->m_host;

		return retVal;
	}

	return false;
}


istd::IChangeableUniquePtr CServerConnectionInterfaceParam::CloneMe(CompatibilityMode mode) const
{
	istd::TDelPtr<CServerConnectionInterfaceParam> retVal(new CServerConnectionInterfaceParam);
	retVal->m_isSinglePort = m_isSinglePort;
	if (retVal->CopyFrom(*this, mode)){
		return retVal.PopPtr();
	}

	return nullptr;
}


bool CServerConnectionInterfaceParam::ResetData(CompatibilityMode /*mode*/)
{
	istd::CChangeNotifier changeNotifier(this);

	m_interfaceMap.clear();
	m_pathMap.clear();
	m_connectionFlags = CF_DEFAULT;
	m_host.clear();

	return true;
}


// private methods

void CServerConnectionInterfaceParam::RemoveIgnoredPort()
{
	if (m_isSinglePort){
		m_interfaceMap.remove(PT_WEBSOCKET);
	}
}


} // namespace imtcom


