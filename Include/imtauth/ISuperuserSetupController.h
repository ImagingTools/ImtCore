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
	Creation of the first superuser by a client that may have to ask the user for the setup token of the server.

	A client on the machine of the server reads the token from its file (see ISetupTokenController). A client elsewhere
	asks the user for it: the administrator copies it from the file named in the log of the server.

	\ingroup Authentication
*/
class ISuperuserSetupController: virtual public istd::IPolymorphic
{
public:
	enum class SetupStatus
	{
		ExistingUser,
		NoTokenRequired,
		LocalToken,
		InputRequired,
		Error
	};

	/** Check the account and token requirement in a single request. */
	virtual SetupStatus GetSetupStatus(QString& errorMessage) const = 0;

	bool IsSetupTokenInputRequired() const
	{
		QString errorMessage;

		return GetSetupStatus(errorMessage) == SetupStatus::InputRequired;
	}

	/**
		Create the superuser.
		\param password		Password of the superuser.
		\param setupToken	Token entered by the user. If empty, the token read from the file of the server is sent, if any.
		\param errorMessage	Why the superuser was not created, as the server says it.
		\return \c true if the superuser was created.
	*/
	virtual bool CreateSuperuser(const QByteArray& password, const QByteArray& setupToken, QString& errorMessage) const = 0;
};


} // namespace imtauth


