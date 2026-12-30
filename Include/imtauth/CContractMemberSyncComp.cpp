// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CContractMemberSyncComp.h>


#include <QtCore/QMutexLocker>

// ImtCore includes
#include <imtauth/TenantEvents.h>
#include <imtbase/ICollectionInfo.h>
#include <imtbase/IObjectCollection.h>


namespace imtauth
{


// protected methods

// reimplemented (icomp::CComponentBase)

void CContractMemberSyncComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	if (m_userCollectionModelCompPtr.IsValid()){
		BaseClass2::RegisterModel(m_userCollectionModelCompPtr.GetPtr(), MI_USERS);
	}

	if (m_groupCollectionModelCompPtr.IsValid()){
		BaseClass2::RegisterModel(m_groupCollectionModelCompPtr.GetPtr(), MI_GROUPS);
	}

	if (m_membershipManagerModelCompPtr.IsValid()){
		BaseClass2::RegisterModel(m_membershipManagerModelCompPtr.GetPtr(), MI_MEMBERSHIPS);
	}

	QObject::connect(&m_retryTimer, &QTimer::timeout, &m_retryTimer, [this](){ RetryPendingOffers(); });
	m_retryTimer.start(5000);
}


void CContractMemberSyncComp::OnComponentDestroyed()
{
	m_retryTimer.stop();
	BaseClass2::UnregisterAllModels();

	BaseClass::OnComponentDestroyed();
}


// reimplemented (imod::CMultiModelDispatcherBase)

void CContractMemberSyncComp::OnModelChanged(int modelId, const istd::IChangeable::ChangeSet& changeSet)
{
	if (modelId == MI_MEMBERSHIPS){
		for (const QVariantMap& event : TenantEvent::GetEvents(changeSet)){
			const QString type = event.value(TenantEvent::s_type).toString();
			if (type == TenantEvent::s_membershipAdded){
				OfferWithRetry(MI_USERS, event.value(TenantEvent::s_userId).toByteArray());
			}
			else if (type == TenantEvent::s_membershipRemoved){
				m_contractManagerCompPtr->NotifyContractAudienceChanged(event.value(TenantEvent::s_tenantId).toByteArray());
			}
		}

		return;
	}

	const QByteArray elementId = GetChangedElementId(changeSet);
	if (!elementId.isEmpty()){
		OfferWithRetry(static_cast<ModelId>(modelId), elementId);
	}

	const bool isRemoved = changeSet.Contains(imtbase::ICollectionInfo::CF_REMOVED);
	if (elementId.isEmpty() && !isRemoved){
		return;
	}

	// A changed user concerns some contracts only. A changed group may bind other users by any contract
	QByteArrayList userIds;
	if (modelId == MI_USERS){
		if (!elementId.isEmpty()){
			userIds.append(elementId);
		}

		if (isRemoved){
			const auto removeInfo = changeSet.GetChangeInfo(imtbase::ICollectionInfo::CN_ELEMENTS_REMOVED).value<imtbase::ICollectionInfo::ElementsRemoveInfo>();
			// Users that are not named may be any
			userIds = removeInfo.elementIds.isEmpty() ? QByteArrayList() : userIds + removeInfo.elementIds;
		}
	}

	m_contractManagerCompPtr->NotifyContractAudienceChanged(QByteArray(), userIds);
}


// private methods

void CContractMemberSyncComp::OfferWithRetry(ModelId modelId, const QByteArray& id)
{
	if (id.isEmpty()){
		return;
	}

	const bool isRead = modelId == MI_USERS ? m_contractManagerCompPtr->OfferTermsToMember(id) : m_contractManagerCompPtr->OfferTermsOfGroup(id);
	if (!isRead){
		QMutexLocker locker(&m_retryMutex);
		QSet<QByteArray>& pending = modelId == MI_USERS ? m_pendingUsers : m_pendingGroups;
		pending.insert(id);
	}
}


void CContractMemberSyncComp::RetryPendingOffers()
{
	QSet<QByteArray> users;
	QSet<QByteArray> groups;
	{
		QMutexLocker locker(&m_retryMutex);
		users.swap(m_pendingUsers);
		groups.swap(m_pendingGroups);
	}
	for (const QByteArray& userId : users){
		OfferWithRetry(MI_USERS, userId);
	}
	for (const QByteArray& groupId : groups){
		OfferWithRetry(MI_GROUPS, groupId);
	}
}


// private static methods

QByteArray CContractMemberSyncComp::GetChangedElementId(const istd::IChangeable::ChangeSet& changeSet)
{
	if (changeSet.Contains(imtbase::IObjectCollection::CF_OBJECT_DATA_CHANGED)){
		return changeSet.GetChangeInfo(imtbase::IObjectCollection::CN_OBJECT_DATA_CHANGED).toByteArray();
	}

	if (changeSet.Contains(imtbase::ICollectionInfo::CF_ADDED)){
		return changeSet.GetChangeInfo(imtbase::ICollectionInfo::CN_ELEMENT_INSERTED).toByteArray();
	}

	return QByteArray();
}


} // namespace imtauth
