// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/UserIdentifiers.h>


// ImtCore includes
#include <imtauth/CollectionSelection.h>
#include <imtauth/IUserInfo.h>


namespace imtauth
{


namespace UserIdentifiers
{


QByteArrayList FindUsersByLogin(const imtbase::IObjectCollection& userCollection, const QByteArray& login, bool* isReadPtr)
{
	if (isReadPtr != nullptr){
		*isReadPtr = true;
	}

	QByteArrayList retVal;
	if (login.isEmpty()){
		return retVal;
	}

	// The equal login and the ones beginning with it in any case; '_' and '%' match more, the check below sorts them out
	CollectionSelection::FilterExpression expression = CollectionSelection::ColumnEquals("Id", login);
	expression.fieldFilters << CollectionSelection::FieldFilter("Id", QString::fromUtf8(login), imtbase::IComplexCollectionFilter::FO_STARTS_WITH);
	expression.logicalOperation = imtbase::IComplexCollectionFilter::LO_OR;

	bool isRead = true;
	const QByteArrayList candidateIds = CollectionSelection::SelectIds(userCollection, expression, {"Id"}, &isRead);

	const QString lowerLogin = QString::fromUtf8(login).toLower();
	for (const QByteArray& candidateId : candidateIds){
		imtbase::IObjectCollection::DataPtr dataPtr;
		const IUserInfo* userInfoPtr = nullptr;
		if (userCollection.GetObjectData(candidateId, dataPtr)){
			userInfoPtr = dynamic_cast<const IUserInfo*>(dataPtr.GetPtr());
		}

		if (userInfoPtr == nullptr){
			// A candidate that cannot be read may be the user in question
			isRead = false;

			continue;
		}

		if (QString::fromUtf8(userInfoPtr->GetId()).toLower() == lowerLogin){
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


