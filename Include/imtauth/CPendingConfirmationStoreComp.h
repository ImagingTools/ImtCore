// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <icomp/CComponentBase.h>

// ImtCore includes
#include <imtauth/CPendingConfirmationStore.h>


namespace imtauth
{


/**
	The store of the data that waits for a confirmation code, as a component.

	One instance per server, referenced by every request handler that sends confirmation codes (see IPendingConfirmationStore).
*/
class CPendingConfirmationStoreComp:
			public icomp::CComponentBase,
			public CPendingConfirmationStore
{
public:
	using BaseClass = icomp::CComponentBase;

	I_BEGIN_COMPONENT(CPendingConfirmationStoreComp);
		I_REGISTER_INTERFACE(imtauth::IPendingConfirmationStore);
	I_END_COMPONENT;
};


} // namespace imtauth

