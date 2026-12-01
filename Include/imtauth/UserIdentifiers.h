// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>

// ImtCore includes
#include <imtbase/IObjectCollection.h>


namespace imtauth
{


/**
	Logins of users are unique without regard to case (IEC 62443-4-2 CR 1.4): "Admin" and "admin" are one
	identifier, so nobody can take the name of another account by its spelling. Role IDs: CRoleDocumentValidatorComp.
*/
namespace UserIdentifiers
{


/**
	Object IDs of the users whose login is \a login, the case ignored. The collection is asked for the logins that
	begin with \a login (the database ignores the case there), and every candidate is checked after loading.
	\param isReadPtr	Set to false if the collection or a candidate could not be read; the result is incomplete then.
*/
QByteArrayList FindUsersByLogin(const imtbase::IObjectCollection& userCollection, const QByteArray& login, bool* isReadPtr = nullptr);

/**
	Checks a login for a new or changed user.
	\param userObjectId	The user that gets the login; it may already have it.
	\return False if another user has the login in any case, or the users could not be read (with \a errorMessage).
*/
bool IsLoginAvailable(const imtbase::IObjectCollection& userCollection, const QByteArray& login, const QByteArray& userObjectId, QString& errorMessage);


} // namespace UserIdentifiers


} // namespace imtauth


