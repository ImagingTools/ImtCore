// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>

// ACF includes
#include <istd/IChangeable.h>


namespace imtcrypt
{


/**
	Parameter whose value is a secret, e.g. a password: an editor hides it. The value itself is read and set through
	the text or name interface of the parameter.

	\ingroup Cryptography
*/
class ISecretParam: virtual public istd::IChangeable
{
public:
	/// Name of the secret in its store, e.g. smtp/password
	virtual QByteArray GetSecretName() const = 0;
};


} // namespace imtcrypt


