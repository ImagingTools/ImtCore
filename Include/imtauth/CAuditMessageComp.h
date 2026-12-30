// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <icomp/CComponentBase.h>

// ImtCore includes
#include <imtauth/CAuditMessage.h>


namespace imtauth
{


/**
	Message of the audit log as a component, the factory of the objects of its collection.
*/
class CAuditMessageComp:
			public icomp::CComponentBase,
			public CAuditMessage
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CAuditMessageComp);
		I_REGISTER_INTERFACE(IAuditMessage);
		I_REGISTER_INTERFACE(istd::IInformationProvider);
		I_REGISTER_INTERFACE(iser::ISerializable);
		I_REGISTER_INTERFACE(iser::IObject);
	I_END_COMPONENT;
};


} // namespace imtauth


