// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QString>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtauth
{


/**
	One-time token that proves access to the machine of the server when the first superuser is created.

	Until a superuser exists, the setup request is open to anybody who reaches the server. With a setup token it is
	accepted only with the token, which the server writes to a file readable by its owner only: whoever creates the
	superuser must be able to read that file (or the log of the server that names it).

	\ingroup Authentication
*/
class ISetupTokenController: virtual public istd::IPolymorphic
{
public:
	/**
		Create the token if there is none yet; an existing token is kept.
		\param locationPtr	[optional] Where the token was written, for a message to the administrator.
		\return \c false if no token could be written: the setup must then be refused.
	*/
	virtual bool EnsureSetupToken(QString* locationPtr = nullptr) const = 0;

	/**
		Check a token given with the setup request. An empty token or one without a stored token is wrong.
	*/
	virtual bool CheckSetupToken(const QByteArray& token) const = 0;

	/**
		The stored token, for a client that runs on the machine of the server (a desktop application with the server in
		the same process or on the same machine). Empty if there is none.
	*/
	virtual QByteArray ReadSetupToken() const = 0;

	/**
		Remove the token once the superuser was created: it is used once.
	*/
	virtual bool RemoveSetupToken() const = 0;
};


} // namespace imtauth


