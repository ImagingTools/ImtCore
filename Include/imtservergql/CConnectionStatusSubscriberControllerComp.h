// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <imod/CMultiModelDispatcherBase.h>

// ImtCore includes
#include <imtclientgql/IServerCredentialProvider.h>
#include <imtcom/IConnectionStatusProvider.h>
#include <imtservergql/CGqlPublisherCompBase.h>


namespace imtservergql
{


/**
	Tells the clients of this server whether the server behind it can be used: "Connected", "Disconnected", "Unknown"
	or "NotAuthorized", when that server answers but has not authorized this one (with a \c ServerCredentialProvider).
*/
class CConnectionStatusSubscriberControllerComp:
			public imtservergql::CGqlPublisherCompBase,
			protected imod::CMultiModelDispatcherBase
{
public:
	typedef imtservergql::CGqlPublisherCompBase BaseClass;
	typedef imod::CMultiModelDispatcherBase BaseClass2;

	I_BEGIN_COMPONENT(CConnectionStatusSubscriberControllerComp);
		I_ASSIGN(m_connectionStatusProviderCompPtr, "LoginStatusProvider", "Login status provider", true, "LoginStatusProvider");
		I_ASSIGN_TO(m_connectionStatusModelCompPtr, m_connectionStatusProviderCompPtr, true);
		I_ASSIGN(m_serverCredentialCompPtr, "ServerCredentialProvider", "Authorization of this server at the server behind it", false, "ServerCredentialProvider");
		I_ASSIGN_TO(m_serverCredentialModelCompPtr, m_serverCredentialCompPtr, false);
	I_END_COMPONENT;

protected:
	enum ModelId
	{
		MI_CONNECTION_STATUS,
		MI_SERVER_CREDENTIAL
	};

	QString CreateBodySubscription() const;

	// reimplemented (imtservergql::CGqlPublisherCompBase)
	virtual bool IsOpenFor(SubscriberKind subscriberKind, const imtgql::CGqlRequest& gqlRequest) const override;
	virtual bool RegisterSubscription(
				const QByteArray& subscriptionId,
				const imtgql::CGqlRequest& gqlRequest,
				const imthttp::IRequest& networkRequest,
				QString& errorMessage) override;

	// reimplemented (imod::CMultiModelDispatcherBase)
	virtual void OnModelChanged(int modelId, const istd::IChangeable::ChangeSet& changeSet) override;

	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

protected:
	I_REF(imtcom::IConnectionStatusProvider, m_connectionStatusProviderCompPtr);
	I_REF(imod::IModel, m_connectionStatusModelCompPtr);
	I_REF(imtclientgql::IServerCredentialProvider, m_serverCredentialCompPtr);
	I_REF(imod::IModel, m_serverCredentialModelCompPtr);
};


} // namespace imtservergql


