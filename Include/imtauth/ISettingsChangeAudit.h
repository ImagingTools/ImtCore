// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <istd/IPolymorphic.h>


namespace imtauth
{


/**
	Audit of the changes of settings that leaves out the changes a caller reports itself.
	A caller that knows who changes the settings, e.g. a GraphQL controller, reports the event with that actor and marks
	its change, so the observer of the settings (CSettingsAuditComp) does not report the same change a second time.
	The change must be made in the thread of the observer, between the two calls.

	\ingroup Authentication
*/
class ISettingsChangeAudit: virtual public istd::IPolymorphic
{
public:
	/// The following changes of the settings are reported by the caller
	virtual void BeginReportedChange() = 0;
	/// End of the changes started with BeginReportedChange
	virtual void EndReportedChange() = 0;
};


} // namespace imtauth


