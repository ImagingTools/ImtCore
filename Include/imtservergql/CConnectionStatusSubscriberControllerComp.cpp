// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtservergql/CConnectionStatusSubscriberControllerComp.h>


namespace imtservergql
{


// protected methods

QString CConnectionStatusSubscriberControllerComp::CreateBodySubscription() const
{
	if (!m_connectionStatusProviderCompPtr.IsValid()){
		return QString();
	}

	QString data = QStringLiteral("{\"status\": \"%1\"}");

	switch (m_connectionStatusProviderCompPtr->GetConnectionStatus())
	{
	case imtcom::IConnectionStatusProvider::CS_CONNECTED:
		data = data.arg(m_serverCredentialCompPtr.IsValid() && m_serverCredentialCompPtr->GetAuthorizationStatus() == imtclientgql::IServerCredentialProvider::AS_NOT_AUTHORIZED
					? "NotAuthorized"
					: "Connected");
		break;
	case imtcom::IConnectionStatusProvider::CS_DISCONNECTED:
		data = data.arg("Disconnected");
		break;
	case imtcom::IConnectionStatusProvider::CS_UNKNOWN:
		data = data.arg("Unknown");
		break;
	}

	return data;
}


// reimplemented (imtservergql::CGqlPublisherCompBase)

bool CConnectionStatusSubscriberControllerComp::IsOpenFor(SubscriberKind subscriberKind, const imtgql::CGqlRequest& /*gqlRequest*/) const
{
	// The login page shows it, and it tells nothing but the state of a connection; it is addressed to nobody
	return subscriberKind == SK_USER ||
				(subscriberKind == SK_ANONYMOUS && m_readPermissionsAttrPtr.GetCount() == 0);
}


bool CConnectionStatusSubscriberControllerComp::RegisterSubscription(
			const QByteArray& subscriptionId,
			const imtgql::CGqlRequest& gqlRequest,
			const imthttp::IRequest& networkRequest,
			QString& errorMessage)
{
	if (m_commandIdsAttrPtr.GetCount() <= 0){
		return false;
	}

	bool result = BaseClass::RegisterSubscription(subscriptionId, gqlRequest, networkRequest, errorMessage);
	if (result){
		PushDataToSubscriber(subscriptionId, m_commandIdsAttrPtr[0], CreateBodySubscription().toUtf8(), networkRequest);
	}

	return result;
}


// reimplemented (imod::CMultiModelDispatcherBase)

void CConnectionStatusSubscriberControllerComp::OnModelChanged(int /*modelId*/, const istd::IChangeable::ChangeSet& /*changeSet*/)
{
	if (m_commandIdsAttrPtr.GetCount() <= 0){
		return;
	}

	PublishData(m_commandIdsAttrPtr[0], CreateBodySubscription().toUtf8());
}


// reimplemented (icomp::CComponentBase)

void CConnectionStatusSubscriberControllerComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	if (m_connectionStatusModelCompPtr.IsValid()){
		BaseClass2::RegisterModel(m_connectionStatusModelCompPtr.GetPtr(), MI_CONNECTION_STATUS);
	}

	if (m_serverCredentialModelCompPtr.IsValid()){
		BaseClass2::RegisterModel(m_serverCredentialModelCompPtr.GetPtr(), MI_SERVER_CREDENTIAL);
	}
}


void CConnectionStatusSubscriberControllerComp::OnComponentDestroyed()
{
	BaseClass2::UnregisterAllModels();

	BaseClass::OnComponentDestroyed();
}


} // namespace imtservergql

