// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <iprm/IEnableableParam.h>
#include <iprm/ITextParam.h>

// ImtCore includes
#include <imtservergql/CGqlRequestHandlerCompBase.h>
#include <imtauth/IPasswordPolicy.h>
#include <imtauth/ITenantManager.h>
#include <imtauth/ITenantMembershipManager.h>
#include <imtauth/ITenantEntityBindingManager.h>
#include <imtauth/IDelegatedAccess.h>
#include <imtauth/IRoleInfoProvider.h>
#include <imtauth/IExternalLoginController.h>
#include <imtauth/IMfaManager.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Authorization_fwd.h>


namespace imtauthgql
{


/**
	Base of CAuthorizationControllerComp with the references to tenants, delegated access, password policy, external
	sign-in, the second factor and the system use notification. The references are split from the controller to keep the number of static objects of the component
	registration of a single class within the compiler limits (MSVC C2603).
*/
class CAuthorizationControllerCompBase: public sdl::V1_0::imtauth::CAuthorizationGqlHandlerCompBase
{
public:
	typedef sdl::V1_0::imtauth::CAuthorizationGqlHandlerCompBase BaseClass;

	I_BEGIN_BASE_COMPONENT(CAuthorizationControllerCompBase);
		I_ASSIGN(m_tenantManagerCompPtr, "TenantManager", "Tenant manager", false, "TenantManager");
		I_ASSIGN(m_tenantMembershipManagerCompPtr, "TenantMembershipManager", "Tenant membership manager", false, "TenantMembershipManager");
		I_ASSIGN(m_bindingManagerCompPtr, "BindingManager", "Tenant entity binding manager for tenant-scoped adaptation of user roles/groups/permissions", false, "TenantEntityBindingManager");
		I_ASSIGN(m_delegatedAccessCompPtr, "DelegatedAccess", "Permissions given to the users by the contracts of the organizations", false, "ContractDelegatedAccess");
		I_ASSIGN(m_roleInfoProviderCompPtr, "RoleInfoProvider", "Role info provider (used for delegated role product validation)", false, "RoleInfoProvider");
		I_ASSIGN(m_passwordPolicyCompPtr, "PasswordPolicy", "Password policy for password lifetime checks", false, "PasswordPolicy");
		I_ASSIGN(m_externalLoginControllerCompPtr, "ExternalLoginController", "Sign-in with external identity providers", false, "ExternalLoginController");
		I_ASSIGN(m_mfaManagerCompPtr, "MfaManager", "Second factor of the sign-in with a password (TOTP and recovery codes)", false, "MfaManager");
		I_ASSIGN(m_trustExternalMultiFactorAttrPtr, "TrustExternalMultiFactor", "A sign-in the external provider reports with several factors needs no local second factor", true, true);
		I_ASSIGN(m_systemUseNotificationTextParamCompPtr, "SystemUseNotificationTextParam", "System use notification shown before the sign-in (IEC 62443-4-2 CR 1.12); empty: none", false, "SystemUseNotificationTextParam");
		I_ASSIGN(m_systemUseNotificationAcknowledgmentParamCompPtr, "SystemUseNotificationAcknowledgmentParam", "The sign-in needs the acceptance of the system use notification", false, "SystemUseNotificationAcknowledgmentParam");
	I_END_COMPONENT;

protected:
	I_REF(imtauth::ITenantManager, m_tenantManagerCompPtr);
	I_REF(imtauth::ITenantMembershipManager, m_tenantMembershipManagerCompPtr);
	I_REF(imtauth::ITenantEntityBindingManager, m_bindingManagerCompPtr);
	I_REF(imtauth::IDelegatedAccess, m_delegatedAccessCompPtr);
	I_REF(imtauth::IRoleInfoProvider, m_roleInfoProviderCompPtr);
	I_REF(imtauth::IPasswordPolicy, m_passwordPolicyCompPtr);
	I_REF(imtauth::IExternalLoginController, m_externalLoginControllerCompPtr);
	I_REF(imtauth::IMfaManager, m_mfaManagerCompPtr);
	I_ATTR(bool, m_trustExternalMultiFactorAttrPtr);
	I_REF(iprm::ITextParam, m_systemUseNotificationTextParamCompPtr);
	I_REF(iprm::IEnableableParam, m_systemUseNotificationAcknowledgmentParamCompPtr);
};


} // namespace imtauthgql


