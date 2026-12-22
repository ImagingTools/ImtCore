// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/UserIdentifiers.h>


// ImtCore includes
#include <imtauth/CollectionSelection.h>
#include <imtauth/IUserInfo.h>


namespace imtauth
{


namespace UserIdentifiers
{


QString CreateIdentifierKey(const QByteArray& identifier)
{
	return QString::fromUtf8(identifier).toCaseFolded();
}


QByteArrayList FindUsersByLogin(const imtbase::IObjectCollection& userCollection, const QByteArray& login, bool* isReadPtr)
{
	if (isReadPtr != nullptr){
		*isReadPtr = true;
	}

	QByteArrayList retVal;
	if (login.isEmpty()){
		return retVal;
	}

	// The key column compares exactly, so no rule of the database about case or escapes is involved. The exact login
	// finds the user in a collection that has no key column; one that ignores the filter returns every user.
	const QString loginKey = CreateIdentifierKey(login);
	CollectionSelection::FilterExpression expression = CollectionSelection::ColumnEquals(s_loginKeyColumn, loginKey.toUtf8());
	expression.fieldFilters << CollectionSelection::FieldFilter("Id", QString::fromUtf8(login));
	expression.logicalOperation = imtbase::IComplexCollectionFilter::LO_OR;

	bool isRead = true;
	const QByteArrayList candidateIds = CollectionSelection::SelectIds(userCollection, expression, {s_loginKeyColumn, "Id"}, &isRead);

	for (const QByteArray& candidateId : candidateIds){
		imtbase::IObjectCollection::DataPtr dataPtr;
		const IUserInfo* userInfoPtr = nullptr;
		if (userCollection.GetObjectData(candidateId, dataPtr)){
			userInfoPtr = dynamic_cast<const IUserInfo*>(dataPtr.GetPtr());
		}

		if (userInfoPtr == nullptr){
			// A user that cannot be read may be the one holding the login
			isRead = false;

			continue;
		}

		if (CreateIdentifierKey(userInfoPtr->GetId()) == loginKey){
			retVal.append(candidateId);
		}
	}

	if (isReadPtr != nullptr){
		*isReadPtr = isRead;
	}

	return retVal;
}


bool IsLoginAvailable(const imtbase::IObjectCollection& userCollection, const QByteArray& login, const QByteArray& userObjectId, QString& errorMessage)
{
	bool isRead = true;
	const QByteArrayList userIds = FindUsersByLogin(userCollection, login, &isRead);
	if (!isRead){
		errorMessage = QStringLiteral("The users cannot be read to check the login");

		return false;
	}

	for (const QByteArray& userId : userIds){
		if (userId != userObjectId){
			errorMessage = QStringLiteral("Username already exists");

			return false;
		}
	}

	return true;
}


QString CreateMailKey(const QString& mail)
{
	// The same key as of a login, so the keys filled in by IdentifierKeyColumn match
	return CreateIdentifierKey(mail.toUtf8());
}


QByteArrayList FindUsersByMail(const imtbase::IObjectCollection& userCollection, const QString& mail, bool* isReadPtr)
{
	if (isReadPtr != nullptr){
		*isReadPtr = true;
	}

	QByteArrayList retVal;
	const QString mailKey = CreateMailKey(mail);
	if (mailKey.isEmpty()){
		return retVal;
	}

	// As FindUsersByLogin: the key column, or the exact e-mail in a collection without it
	CollectionSelection::FilterExpression expression = CollectionSelection::ColumnEquals(s_mailKeyColumn, mailKey.toUtf8());
	expression.fieldFilters << CollectionSelection::FieldFilter("Mail", mail);
	expression.logicalOperation = imtbase::IComplexCollectionFilter::LO_OR;

	bool isRead = true;
	const QByteArrayList candidateIds = CollectionSelection::SelectIds(userCollection, expression, {s_mailKeyColumn, "Mail"}, &isRead);

	for (const QByteArray& candidateId : candidateIds){
		imtbase::IObjectCollection::DataPtr dataPtr;
		const IUserInfo* userInfoPtr = nullptr;
		if (userCollection.GetObjectData(candidateId, dataPtr)){
			userInfoPtr = dynamic_cast<const IUserInfo*>(dataPtr.GetPtr());
		}

		if (userInfoPtr == nullptr){
			isRead = false;

			continue;
		}

		if (CreateMailKey(userInfoPtr->GetMail()) == mailKey){
			retVal.append(candidateId);
		}
	}

	if (isReadPtr != nullptr){
		*isReadPtr = isRead;
	}

	return retVal;
}


bool IsMailAvailable(const imtbase::IObjectCollection& userCollection, const QString& mail, const QByteArray& userObjectId, QString& errorMessage)
{
	if (CreateMailKey(mail).isEmpty()){
		return true;
	}

	bool isRead = true;
	const QByteArrayList userIds = FindUsersByMail(userCollection, mail, &isRead);
	if (!isRead){
		errorMessage = QStringLiteral("The users cannot be read to check the e-mail");

		return false;
	}

	for (const QByteArray& userId : userIds){
		if (userId != userObjectId){
			errorMessage = QStringLiteral("E-mail already exists");

			return false;
		}
	}

	return true;
}


QByteArray FindUserBySignInName(const imtbase::IObjectCollection& userCollection, const QByteArray& name, bool* isReadPtr)
{
	if (isReadPtr != nullptr){
		*isReadPtr = true;
	}

	if (name.isEmpty()){
		return QByteArray();
	}

	bool isRead = true;
	const QByteArrayList candidateIds = CollectionSelection::SelectIds(userCollection, CollectionSelection::ColumnEquals("Id", name), {"Id"}, &isRead);
	for (const QByteArray& candidateId : candidateIds){
		imtbase::IObjectCollection::DataPtr dataPtr;
		const IUserInfo* userInfoPtr = nullptr;
		if (userCollection.GetObjectData(candidateId, dataPtr)){
			userInfoPtr = dynamic_cast<const IUserInfo*>(dataPtr.GetPtr());
		}

		if (userInfoPtr == nullptr){
			isRead = false;

			continue;
		}

		// The login comes first: an e-mail never takes the sign-in of the account with this login
		if (userInfoPtr->GetId() == name){
			if (isReadPtr != nullptr){
				*isReadPtr = isRead;
			}

			return candidateId;
		}
	}

	QByteArray retVal;
	if (isRead && name.contains('@')){
		const QByteArrayList userIds = FindUsersByMail(userCollection, QString::fromUtf8(name), &isRead);
		// An unreadable user may be a second owner of the e-mail
		if (isRead && userIds.count() == 1){
			retVal = userIds.first();
		}
	}

	if (isReadPtr != nullptr){
		*isReadPtr = isRead;
	}

	return retVal;
}


} // namespace UserIdentifiers


} // namespace imtauth
