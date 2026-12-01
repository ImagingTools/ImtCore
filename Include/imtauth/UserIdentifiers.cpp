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


} // namespace UserIdentifiers


} // namespace imtauth


