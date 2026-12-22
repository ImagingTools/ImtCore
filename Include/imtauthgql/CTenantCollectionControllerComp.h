// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QMutex>
#include <QtCore/QVariantMap>

// ImtCore includes
#include <imtauth/IDelegatedAccess.h>
#include <imtauth/ITenantMembershipManager.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Tenants_fwd.h>


namespace imtauthgql
{


class CTenantCollectionControllerComp: public sdl::V1_0::imtauth::CTenantCollectionControllerCompBase
{
public:
	typedef sdl::V1_0::imtauth::CTenantCollectionControllerCompBase BaseClass;

	I_BEGIN_COMPONENT(CTenantCollectionControllerComp);
		I_ASSIGN(m_membershipManagerCompPtr, "MembershipManager", "Tenant membership manager for member count", false, "MembershipManager");
		I_ASSIGN(m_userCollectionCompPtr, "UserCollection", "Collection of users", true, "UserCollection");
		I_ASSIGN(m_delegatedAccessCompPtr, "DelegatedAccess", "Organizations giving the user permissions by their contracts", false, "ContractDelegatedAccess");
	I_END_COMPONENT;

protected:
	// reimplemented (sdl::V1_0::imtauth::CTenantCollectionControllerCompBase)
	virtual bool CreateRepresentationFromObject(
				const imtbase::IObjectCollectionIterator& objectCollectionIterator,
				const sdl::V1_0::imtauth::CGetTenantListGqlRequest& getTenantListRequest,
				sdl::V1_0::imtauth::CTenantItemData& representationObject,
				QString& errorMessage) const override;
	virtual void SetAdditionalFilters(
				const imtgql::CGqlRequest& gqlRequest,
				const imtgql::CGqlParamObject& viewParamsGql,
				iprm::CParamsSet* filterParamsPtr) const override;

	// reimplemented (imtservergql::CObjectCollectionControllerCompBase)
	virtual bool OnBeforeRemoveElements(const QByteArrayList& elementIds, const ::imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const override;
	virtual void OnAfterRemoveElements(const QByteArrayList& elementIds, const ::imtgql::CGqlRequest& gqlRequest) const override;
	virtual bool CheckObjectAccess(
				const imtgql::CGqlRequest& gqlRequest,
				const QByteArrayList& objectIds,
				imtauth::IDocumentShareInfo::AccessLevel accessLevel,
				QString& errorMessage) const override;

private:
	I_REF(imtauth::ITenantMembershipManager, m_membershipManagerCompPtr);
	I_REF(imtbase::IObjectCollection, m_userCollectionCompPtr);
	I_REF(imtauth::IDelegatedAccess, m_delegatedAccessCompPtr);

	// The members of the organizations being removed, read before the database removes them; a failed removal keeps its entry until the next one
	mutable QMutex m_membershipRemovalsMutex;
	mutable QHash<QByteArray, QList<QVariantMap>> m_membershipRemovals;
};


} // namespace imtauthgql
