// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QList>

// ACF includes
#include <istd/IPolymorphic.h>

// ImtCore includes
#include <imtauth/IExternalOidcProvider.h>


namespace imtauth
{


/**
	External identity providers configured at run time, e.g. one OpenID Connect provider per customer organization.
	The list is read at every call, so a change of the configuration takes effect without a restart.
	\ingroup Authorization
*/
class IExternalOidcProviderList: virtual public istd::IPolymorphic
{
public:
	typedef QList<IExternalOidcProviderSharedPtr> Providers;

	virtual Providers GetProviders() const = 0;
};


} // namespace imtauth


