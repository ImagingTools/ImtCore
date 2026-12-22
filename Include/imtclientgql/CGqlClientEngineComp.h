// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <icomp/CComponentBase.h>
#include <ibase/IApplicationInfo.h>

// ImtCore includes
#include <imtcom/IServerConnectionInterface.h>
#include <imtclientgql/IClientProtocolEngine.h>
#include <imtclientgql/IServerCredentialProvider.h>


namespace imtclientgql
{


class CGqlClientEngineComp:
		public icomp::CComponentBase,
		virtual public imtclientgql::IClientProtocolEngine
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CGqlClientEngineComp);
		I_REGISTER_INTERFACE(imtclientgql::IClientProtocolEngine);
		I_ASSIGN(m_serverConnectionCompPtr, "ServerConnectionInterface", "Server connnection settings", false, "ServerConnectionInterface");
		I_ASSIGN(m_prefixServerAttrPtr, "ServerPrefix", "Prefix Server", false, "/");
		I_ASSIGN(m_applicationInfoCompPtr, "ApplicationInfo", "Application info", false, "ApplicationInfo");
		I_ASSIGN(m_clientProductIdAttrPtr, "ClientProductId", "Product of this server when the client sends no product", false, "");
		I_ASSIGN(m_serverCredentialCompPtr, "ServerCredentialProvider", "Token of this server, sent with every request to prove the product the request comes through", false, "ServerCredentialProvider");
		I_ASSIGN(m_forwardUserTokenAttrPtr, "ForwardUserToken", "Send the token of the user of a request on. Disabled, this server acts with its own token: the server behind it does not know the users of this one", true, true);
	I_END_COMPONENT;

	CGqlClientEngineComp();

	// reimplemented (imtclientgql::IClientProtocolEngine)
	virtual QNetworkRequest* CreateNetworkRequest(const imtgql::IGqlRequest& request, imtbase::IUrlParam* = nullptr) const override;

private:
	I_ATTR(QByteArray, m_prefixServerAttrPtr);
	I_ATTR(bool, m_forwardUserTokenAttrPtr);
	I_ATTR(QByteArray, m_clientProductIdAttrPtr);
	I_REF(imtcom::IServerConnectionInterface, m_serverConnectionCompPtr);
	I_REF(ibase::IApplicationInfo, m_applicationInfoCompPtr);
	I_REF(IServerCredentialProvider, m_serverCredentialCompPtr);
};


} // namespace imtclientgql


