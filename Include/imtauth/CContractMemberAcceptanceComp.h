// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <icomp/CComponentBase.h>

// ImtCore includes
#include <imtauth/CContractMemberAcceptance.h>


namespace imtauth
{


class CContractMemberAcceptanceComp:
			public icomp::CComponentBase,
			public CIdentifiableContractMemberAcceptance
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CContractMemberAcceptanceComp);
		I_REGISTER_INTERFACE(IContractMemberAcceptance);
		I_REGISTER_INTERFACE(iser::ISerializable);
	I_END_COMPONENT;
};


} // namespace imtauth


