// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QString>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtauth
{


/**
	Sign-in with a password and, if the account has one, the code of the second factor.

	\ingroup Authentication
*/
class ISecondFactorLogin: virtual public istd::IPolymorphic
{
public:
	enum LoginResult
	{
		/// The user is signed in
		LR_OK,
		/// Wrong credentials or code, locked or disabled account, or no answer of the server
		LR_FAILED,
		/// The password is right; the code of the authenticator app or a recovery code is needed
		LR_SECOND_FACTOR_REQUIRED,
		/// The password is right; the account must set up a second factor first (in the web application)
		LR_SECOND_FACTOR_SETUP_REQUIRED
	};

	/**
		\param secondFactorCode	Code of the authenticator app or a recovery code; empty for the first step.
	*/
	virtual LoginResult LoginWithSecondFactor(const QString& userName, const QString& password, const QString& secondFactorCode) = 0;
};


} // namespace imtauth


