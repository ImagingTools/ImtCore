// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imttag/CTagOperationContext.h>


namespace imttag
{


// public methods

CTagOperationContext::CTagOperationContext()
	:m_hasTenantFilter(false)
{
}


const imtauth::ITenantFilterParam* CTagOperationContext::GetTenantFilter() const
{
	return m_hasTenantFilter ? &m_tenantFilter : nullptr;
}


void CTagOperationContext::SetTenantFilter(const imtauth::ITenantFilterParam* tenantFilterPtr)
{
	if (tenantFilterPtr == nullptr){
		m_hasTenantFilter = false;

		return;
	}

	m_hasTenantFilter = m_tenantFilter.CopyFrom(*tenantFilterPtr);
}


} // namespace imttag


