// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QRecursiveMutex>

// ACF includes
#include <iprm/IEnableableParam.h>

// ImtCore includes
#include <imtsettings/CScriptedParamCompBase.h>
#include <imtcom/CServerConnectionInterfaceParam.h>


namespace imtcom
{


/**
	The connection interface of a server in the settings described by a schema (imtsettings::IScriptedSettings), as
	an IServerConnectionInterface: a replacement of CServerConnectionInterfaceParamComp
	(ImtComPck/ServerConnectionInterfaceParam) for the servers (e.g. imtrest::CTcpServerComp), the connections of
	the service (imtservice::CConnectionCollectionComp) and Agentino.
	Path is the group of the schema with the parameters "Host" (text), "HttpPort" and "WebSocketPort" (integer),
	e.g. Server. A protocol is supported if its default port attribute is set; the attributes also give the values
	when the settings are not available. The connection flags and the paths are not settings: they are kept in
	memory (with ExternalEnableSSL the flags are secure as long as it is enabled).
	A change of the settings is notified only if one of these parameters changed.
	For a settings file of the ACF serialization holding the parameter it is stored as by
	CServerConnectionInterfaceParam (Host, ConnectionFlags, Interfaces, Paths): an older version of the application
	reads it. A value read from such a file is ignored.
	\ingroup Settings
*/
class CScriptedServerConnectionInterfaceComp:
			public imtsettings::CScriptedParamCompBase,
			public CServerConnectionInterfaceParam
{
public:
	typedef imtsettings::CScriptedParamCompBase BaseClass;
	typedef CServerConnectionInterfaceParam BaseClass2;

	I_BEGIN_COMPONENT(CScriptedServerConnectionInterfaceComp);
		I_REGISTER_INTERFACE(IServerConnectionInterface);
		I_REGISTER_INTERFACE(iser::ISerializable);
		I_REGISTER_INTERFACE(istd::IChangeable);
		I_ASSIGN(m_defaultHostAttrPtr, "DefaultHost", "Host when the settings are not available", true, "localhost");
		I_ASSIGN(m_defaultHttpPortAttrPtr, "DefaultHttpPort", "HTTP port when the settings are not available; not set: no HTTP", false, 9001);
		I_ASSIGN(m_defaultWebSocketPortAttrPtr, "DefaultWebSocketPort", "WebSocket port when the settings are not available; not set: no WebSocket", false, 9000);
		I_ASSIGN(m_sslEnabledCompPtr, "ExternalEnableSSL", "External SSL configuration: the connection is secure while it is enabled", false, "ExternalEnableSSL");
	I_END_COMPONENT;

	// reimplemented (imtcom::IServerConnectionInterface)
	virtual int GetConnectionFlags() const override;
	virtual void SetConnectionFlags(int connectionFlags) override;
	virtual QString GetHost() const override;
	virtual void SetHost(const QString& host) override;
	virtual int GetPort(ProtocolType protocol) const override;
	virtual void SetPort(ProtocolType protocol, int port) override;
	virtual ProtocolTypes GetSupportedProtocols() const override;
	virtual bool GetUrl(ProtocolType protocol, QUrl& url) const override;
	virtual QString GetPath(ProtocolType protocol) const override;
	virtual void SetPath(ProtocolType protocol, const QString& path) override;

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;

	// reimplemented (istd::IChangeable)
	virtual bool CopyFrom(const IChangeable& object, CompatibilityMode mode = CM_WITHOUT_REFS) override;
	virtual bool IsEqual(const IChangeable& object) const override;
	virtual istd::IChangeableUniquePtr CloneMe(CompatibilityMode mode = CM_WITHOUT_REFS) const override;
	virtual bool ResetData(CompatibilityMode mode = CM_WITHOUT_REFS) override;

protected:
	/// The parameter of the schema holding the port of the protocol; empty if the port is not a setting
	static QByteArray GetPortId(ProtocolType protocol);

	/// A copy of the current values
	void TakeSnapshot(CServerConnectionInterfaceParam& snapshot) const;

	/// The values of the group (an object) or, without the settings, of the attributes
	void TakeValues(const QJsonValue& group);

	// reimplemented (imtsettings::CScriptedParamCompBase)
	virtual void OnSettingsValueChanged(const QJsonValue& value) override;

	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;

private:
	I_ATTR(QString, m_defaultHostAttrPtr);
	I_ATTR(int, m_defaultHttpPortAttrPtr);
	I_ATTR(int, m_defaultWebSocketPortAttrPtr);
	I_REF(iprm::IEnableableParam, m_sslEnabledCompPtr);

	// The members of CServerConnectionInterfaceParam are the values of the settings, read in other threads
	mutable QRecursiveMutex m_valuesMutex;
};


} // namespace imtcom


