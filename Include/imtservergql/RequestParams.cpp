// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtservergql/RequestParams.h>


// ACF includes
#include <iprm/CIdParam.h>

// ImtCore includes
#include <imtgql/IGqlContext.h>


namespace imtservergql
{


std::unique_ptr<iprm::CParamsSet> CreateLanguageParams(const imtgql::CGqlRequest& gqlRequest)
{
	iprm::CIdParam* languageParamPtr = new iprm::CIdParam;

	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr != nullptr){
		languageParamPtr->SetId(gqlContextPtr->GetLanguageId());
	}

	std::unique_ptr<iprm::CParamsSet> paramsPtr = std::make_unique<iprm::CParamsSet>();
	paramsPtr->SetEditableParameter("LanguageParam", languageParamPtr, true);

	return paramsPtr;
}


} // namespace imtservergql


