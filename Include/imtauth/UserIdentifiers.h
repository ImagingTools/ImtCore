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

	The database does not compare the case itself: SQLite LIKE folds ASCII letters only, and PostgreSQL ILIKE takes a
	backslash as an escape. Instead every revision of a user or role stores the key of its identifier in a column of its
	own (LoginKey, RoleIdKey, see imtauthdb::IdentifierKeyColumn), and the lookup compares that column exactly.
*/
namespace UserIdentifiers
{


/// Column of the users with the key of the login
static const QByteArray s_loginKeyColumn = QByteArrayLiteral("LoginKey");

/// Column of the roles with the key of the role ID
static const QByteArray s_roleIdKeyColumn = QByteArrayLiteral("RoleIdKey");


/**
	Key of a login or role ID: the identifier case folded. Two identifiers are the same if their keys are equal.
	\note The stored keys are made with this function: changing it needs a migration of the LoginKey and RoleIdKey columns.
*/
QString CreateIdentifierKey(const QByteArray& identifier);

/**
	Object IDs of the users whose login is \a login, the case ignored. The collection is asked for the users with the
	same key of the login, or with exactly this login (a collection without the key column), and every candidate is
	checked after loading.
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


