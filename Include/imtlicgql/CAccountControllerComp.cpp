// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtlicgql/CAccountControllerComp.h>

// Qt includes
#include <QtCore/QJsonObject>
#include <QtCore/QJsonValue>

// ImtCore includes
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/ImtCollection.h>
#include <imtaccount/CCompanyInfo.h>
#include <imtauth/CollectionSelection.h>


namespace imtlicgql
{


// protected methods

// reimplemented (imtservergql::CObjectCollectionControllerCompBase)

QJsonObject CAccountControllerComp::GetObjectFromRequest(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const
{
	if (!m_objectCollectionCompPtr.IsValid()){
		errorMessage = QStringLiteral("Internal error");
		SendErrorMessage(0, errorMessage, "CAccountControllerComp");

		return QJsonObject();
	}

	QByteArray accountId = GetObjectIdFromInputParams(gqlRequest.GetParams());

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (m_objectCollectionCompPtr->GetObjectData(accountId, dataPtr)){
		const imtaccount::CCompanyInfo* companyInfoPtr = dynamic_cast<const imtaccount::CCompanyInfo*>(dataPtr.GetPtr());
		if (companyInfoPtr != nullptr){
			QJsonObject rootObj;
			QJsonObject dataObj;

			QString accountName = companyInfoPtr->GetName();
			QString accountDescription = companyInfoPtr->GetDescription();
			QString mail = companyInfoPtr->GetEmail();
			QByteArrayList groups = companyInfoPtr->GetGroups();

			std::sort(groups.begin(), groups.end());

			const imtaccount::IAddressProvider* addressProviderPtr = companyInfoPtr->GetAddresses();
			if (addressProviderPtr != nullptr){
				imtbase::ICollectionInfo::Ids addressesIds = addressProviderPtr->GetAddressList().GetElementIds();
				for (const imtbase::ICollectionInfo::Id& addressId : addressesIds){
					const imtaccount::IAddress* addressPtr = addressProviderPtr->GetAddress(addressId);
					if (addressPtr != nullptr){
						dataObj.insert(QStringLiteral("Country"), QJsonValue::fromVariant(addressPtr->GetCountry()));
						dataObj.insert(QStringLiteral("City"), QJsonValue::fromVariant(addressPtr->GetCity()));

						QString postalCodeStr;

						int postalCode = addressPtr->GetPostalCode();
						if (postalCode > 0){
							postalCodeStr = QString::number(postalCode);
						}

						dataObj.insert(QStringLiteral("PostalCode"), QJsonValue::fromVariant(postalCodeStr));
						dataObj.insert(QStringLiteral("Street"), QJsonValue::fromVariant(addressPtr->GetStreet()));

						break;
					}
				}
			}

			dataObj.insert(QStringLiteral("Id"), QJsonValue::fromVariant(accountId));
			dataObj.insert(QStringLiteral("Name"), QJsonValue::fromVariant(accountName));
			dataObj.insert(QStringLiteral("Description"), QJsonValue::fromVariant(accountDescription));
			dataObj.insert(QStringLiteral("Email"), QJsonValue::fromVariant(mail));
			dataObj.insert(QStringLiteral("Groups"), QJsonValue::fromVariant(groups.join(';')));

			rootObj.insert(QStringLiteral("data"), dataObj);
			return rootObj;
		}
	}

	errorMessage = QT_TR_NOOP(QStringLiteral("Unable to get an account with ID: '%1'.").arg(accountId));
	SendErrorMessage(0, errorMessage, "CAccountControllerComp");

	return QJsonObject();
}


istd::IChangeableUniquePtr CAccountControllerComp::CreateObjectFromInputParams(
			const QList<imtgql::CGqlParamObject>& inputParams,
			QByteArray& objectId,
			QString& errorMessage) const
{
	if (!m_accountInfoFactCompPtr.IsValid() || !m_objectCollectionCompPtr.IsValid()){
		errorMessage = QStringLiteral("Internal error");
		SendErrorMessage(0, errorMessage, "CAccountControllerComp");

		return nullptr;
	}

	if (!inputParams.isEmpty()){
		objectId = GetObjectIdFromInputParams(inputParams.first());
	}
	if (objectId.isEmpty()){
		objectId = QUuid::createUuid().toString(QUuid::WithoutBraces).toUtf8();
	}

	QByteArray itemData = inputParams.at(0).GetParamArgumentValue("Item").toByteArray();
	if (!itemData.isEmpty()){
		istd::TUniqueInterfacePtr<imtaccount::ICompanyInfo> companyInstancePtr = m_accountInfoFactCompPtr.CreateInstance();
		if (!companyInstancePtr.IsValid()){
			errorMessage = QStringLiteral("Unable to create an instance of the company object.");
			SendErrorMessage(0, errorMessage, "CAccountControllerComp");

			return nullptr;
		}

		imtaccount::CIdentifiableCompanyInfo* companyInfoPtr = dynamic_cast<imtaccount::CIdentifiableCompanyInfo*>(companyInstancePtr.GetPtr());
		if (companyInfoPtr == nullptr){
			errorMessage = QT_TR_NOOP("Unable to get an account info!");
			SendErrorMessage(0, errorMessage, "CAccountControllerComp");

			return nullptr;
		}

		imtbase::CTreeItemModel itemModel;
		itemModel.CreateFromJson(itemData);

		companyInfoPtr->SetObjectUuid(objectId);

		QString name;
		QString description;

		if (itemModel.ContainsKey("Name")){
			name = itemModel.GetData("Name").toString();
		}

		if (name.isEmpty()){
			errorMessage = QT_TR_NOOP("Account name can't be empty");
			SendErrorMessage(0, errorMessage, "CAccountControllerComp");

			return nullptr;
		}

		bool isNameUsed = false;
		const bool isRead = imtauth::CollectionSelection::ReadObjects(
					*m_objectCollectionCompPtr,
					imtauth::CollectionSelection::FilterExpression(),
					[&](const QByteArray& collectionId, const imtbase::IObjectCollection::DataPtr& dataPtr){
						const imtaccount::IContactBaseInfo* accountInfoPtr = dynamic_cast<const imtaccount::IContactBaseInfo*>(dataPtr.GetPtr());
						if (accountInfoPtr != nullptr && collectionId != objectId && accountInfoPtr->GetName() == name){
							isNameUsed = true;
						}

						return true;
					});
		if (isNameUsed){
			errorMessage = QT_TR_NOOP("Account Name already exists");
			return nullptr;
		}

		if (!isRead){
			errorMessage = QT_TR_NOOP("The accounts cannot be read, the account name is not checked");
			SendErrorMessage(0, errorMessage, "CAccountControllerComp");

			return nullptr;
		}

		companyInfoPtr->SetName(name);

		if (itemModel.ContainsKey("Description")){
			description = itemModel.GetData("Description").toString();
			companyInfoPtr->SetDescription(description);
		}

		if (itemModel.ContainsKey("Email")){
			QString email = itemModel.GetData("Email").toString();
			companyInfoPtr->SetEmail(email);
		}

		if (itemModel.ContainsKey("CompanyName")){
			QString companyName = itemModel.GetData("CompanyName").toString();
		}

		imtaccount::CAddress address;
		if (itemModel.ContainsKey("Country")){
			QString country = itemModel.GetData("Country").toString();
			address.SetCountry(country);
		}

		if (itemModel.ContainsKey("City")){
			QString city = itemModel.GetData("City").toString();
			address.SetCity(city);
		}

		if (itemModel.ContainsKey("PostalCode")){
			QString postalCodeStr = itemModel.GetData("PostalCode").toString();

			address.SetPostalCode(postalCodeStr.toInt());
		}

		if (itemModel.ContainsKey("Street")){
			QString street = itemModel.GetData("Street").toString();
			address.SetStreet(street);
		}

		companyInfoPtr->AddAddress(address);

		if (itemModel.ContainsKey("Groups")){
			QByteArray groups = itemModel.GetData("Groups").toByteArray();
			if (!groups.isEmpty()){
				QByteArrayList groupIds = groups.split(';');
				for (const QByteArray& groupId : groupIds){
					companyInfoPtr->AddGroup(groupId);
				}
			}
		}

		return companyInfoPtr;
	}

	errorMessage = QStringLiteral("Can not create account: %1").arg(objectId);
	SendErrorMessage(0, errorMessage, "CAccountControllerComp");

	return nullptr;
}


} // namespace imtlicgql


