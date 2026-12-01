// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtcrypt
{


/**
	Key of a server for the encryption of secrets at rest.

	\ingroup Cryptography
*/
class ISecretKeyProvider: virtual public istd::IPolymorphic
{
public:
	/**
		The key (32 bytes), or empty if it is not available. A caller must then refuse the operation.
	*/
	virtual QByteArray GetSecretKey() const = 0;
};


} // namespace imtcrypt


