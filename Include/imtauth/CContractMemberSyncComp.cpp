// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CContractMemberSyncComp.h>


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
}


void CContractMemberSyncComp::OnComponentDestroyed()
{
	BaseClass2::UnregisterAllModels();

	BaseClass::OnComponentDestroyed();
}


// reimplemented (imod::CMultiModelDispatcherBase)

void CContractMemberSyncComp::OnModelChanged(int modelId, const istd::IChangeable::ChangeSet& changeSet)
{
	if (modelId == MI_MEMBERSHIPS){
		for (const QVariantMap& event : TenantEvent::GetEvents(changeSet)){
			if (event.value(TenantEvent::s_type).toString() == TenantEvent::s_membershipAdded){
				m_contractManagerCompPtr->OfferTermsToMember(event.value(TenantEvent::s_userId).toByteArray());
			}
		}

		return;
	}

	const QByteArray elementId = GetChangedElementId(changeSet);
	if (elementId.isEmpty()){
		return;
	}

	const bool isRead = (modelId == MI_USERS)
				? m_contractManagerCompPtr->OfferTermsToMember(elementId)
				: m_contractManagerCompPtr->OfferTermsOfGroup(elementId);
	if (!isRead){
		SendWarningMessage(0, QStringLiteral("The contracts bound by '%1' could not be read completely: some users are not asked to answer").arg(QString::fromUtf8(elementId)), "CContractMemberSyncComp");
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


