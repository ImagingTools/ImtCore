// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauth/CTenantFilterParam.h>
#include <imtbase/COperationContext.h>


namespace imttag
{


/**
	Operation context of tag operations carrying the tenant filter of the request.
	Only with this filter CTagAssignmentManagerComp sees the documents shared with the tenant, and only the ones the filter admits:
	the groups and the distribution rights of the user, and the shares in force (\see imtauth::ITenantFilterParam).
	Without it only the documents of the tenant and the ones of no tenant are visible.
	\ingroup imttag
*/
class CTagOperationContext: public imtbase::COperationContext
{
public:
	CTagOperationContext();

	/**
		Get the tenant filter of the request, nullptr if not set.
	*/
	const imtauth::ITenantFilterParam* GetTenantFilter() const;

	/**
		Set the tenant filter of the request. The filter is copied; nullptr removes it.
	*/
	void SetTenantFilter(const imtauth::ITenantFilterParam* tenantFilterPtr);

private:
	imtauth::CTenantFilterParam m_tenantFilter;
	bool m_hasTenantFilter;
};


} // namespace imttag


