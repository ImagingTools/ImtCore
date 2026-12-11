// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// std includes
#include <memory>

// ACF includes
#include <iprm/CParamsSet.h>

// ImtCore includes
#include <imtgql/CGqlRequest.h>


namespace imtservergql
{


/**
	Parameters of a representation with the language of the caller of a request (LanguageParam), for the translated
	names of the parameters of settings.
*/
std::unique_ptr<iprm::CParamsSet> CreateLanguageParams(const imtgql::CGqlRequest& gqlRequest);


} // namespace imtservergql


