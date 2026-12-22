// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QUrl>

// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtcom/IServerConnectionInterface.h>
#include <imtrest/IBinaryDataProvider.h>


namespace imtserverapp
{


/**
	Provides a file of another server, taken from its /files endpoint, under an own ID; for example the log of the
	authorization server, downloaded through the product server.
*/
class CRemoteBinaryDataProviderComp:
			public ilog::CLoggerComponentBase,
			virtual public imtrest::IBinaryDataProvider
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CRemoteBinaryDataProviderComp);
		I_REGISTER_INTERFACE(imtrest::IBinaryDataProvider);
		I_ASSIGN(m_commandIdAttrPtr, "Command-ID", "ID the file is provided under, nothing is provided if not set", false, "");
		I_ASSIGN(m_remoteDataIdAttrPtr, "RemoteDataId", "ID of the file at the other server", true, "GetServerLog");
		I_ASSIGN(m_serverConnectionCompPtr, "ServerConnectionInterface", "Connection to the other server", true, "ServerConnectionInterface");
		I_ASSIGN(m_serverPrefixAttrPtr, "ServerPrefix", "Application ID of the other server in its URLs", true, "Puma");
		I_ASSIGN(m_timeoutAttrPtr, "Timeout", "Timeout of a request in seconds", true, 30);
	I_END_COMPONENT;

	// reimplemented (imtrest::IBinaryDataProvider)
	virtual bool GetData(
				QByteArray& data,
				const QByteArray& dataId,
				qint64 readFromPosition = 0,
				qint64 readMaxLength = -1) const override;

private:
	QUrl GetRemoteUrl() const;

private:
	I_ATTR(QByteArray, m_commandIdAttrPtr);
	I_ATTR(QByteArray, m_remoteDataIdAttrPtr);
	I_REF(imtcom::IServerConnectionInterface, m_serverConnectionCompPtr);
	I_ATTR(QByteArray, m_serverPrefixAttrPtr);
	I_ATTR(int, m_timeoutAttrPtr);
};


} // namespace imtserverapp


