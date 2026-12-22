// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <icomp/CComponentBase.h>

// ImtCore includes
#include <imtauth/IContractAudience.h>
#include <imtauth/IContractProvider.h>
#include <imtauth/ITenantManager.h>
#include <imtauth/ITenantRelationshipProvider.h>


namespace imtauth
{


/**
	The relationships of the organizations as the links of their contracts show them.
*/
class CContractRelationshipProviderComp:
			public icomp::CComponentBase,
			virtual public ITenantRelationshipProvider
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CContractRelationshipProviderComp);
		I_REGISTER_INTERFACE(ITenantRelationshipProvider);
		I_ASSIGN(m_contractProviderCompPtr, "ContractProvider", "Contracts of the organizations", true, "ContractProvider");
		I_ASSIGN(m_tenantManagerCompPtr, "TenantManager", "Current names of the organizations", false, "TenantManager");
		I_ASSIGN(m_contractAudienceCompPtr, "ContractAudience", "The users of the contracts with people: without it no personal document is given", false, "ContractAudience");
	I_END_COMPONENT;

	// reimplemented (imtauth::ITenantRelationshipProvider)
	virtual RelatedTenantInfos GetRelatedTenants(const QByteArray& tenantId, const QByteArray& productId, QString* tenantNamePtr = nullptr, bool* isReadPtr = nullptr) const override;
	virtual AudienceSharingContracts GetAudienceSharingContracts(const QByteArray& tenantId, const QByteArray& productId, bool* isReadPtr = nullptr) const override;
	virtual RelatedTenantInfos GetPersonalShareTargets(
				const QByteArray& userId,
				const QByteArray& productId,
				const QByteArray& contractId = QByteArray(),
				bool* isReadPtr = nullptr) const override;
	virtual bool FilterBoundAudience(
				const QByteArray& tenantId,
				const QByteArray& productId,
				const QByteArray& contractId,
				const QByteArrayList& userIds,
				QByteArrayList& boundUserIds) const override;

private:
	/**
		Add the decision of the tenant about the documents shared with it under the contract, for the contract and the ones it replaced.
		\return false if the private record of the tenant could not be read.
	*/
	bool AppendSharingDistributions(
				QList<ContractShareDistribution>& distributions,
				const IContractInfo& contract,
				const QByteArray& tenantId,
				const QByteArrayList& contractIds) const;

private:
	I_REF(IContractProvider, m_contractProviderCompPtr);
	I_REF(ITenantManager, m_tenantManagerCompPtr);
	I_REF(IContractAudience, m_contractAudienceCompPtr);
};


} // namespace imtauth


