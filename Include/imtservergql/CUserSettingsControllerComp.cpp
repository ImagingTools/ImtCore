// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtservergql/CUserSettingsControllerComp.h>


// Qt includes
#include <QtCore/QJsonObject>
#include <QtCore/QJsonDocument>

// ACF includes
#include <istd/TOptDelPtr.h>
#include <iprm/CParamsSet.h>
#include <iprm/CIdParam.h>
#include <imod/TModelWrap.h>


namespace imtservergql
{


// protected methods

// reimplemented (imtservergql::CGqlRepresentationDataControllerComp)

QJsonObject CUserSettingsControllerComp::CreateRepresentationFromRequest(
			const imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	if (!m_userSettingsRepresentationControllerCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'm_userSettingsRepresentationControllerCompPtr' was not set", "CUserSettingsControllerComp");
		return QJsonObject();
	}

	if (!m_userSettingsCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'm_userSettingsCollectionCompPtr' was not set", "CUserSettingsControllerComp");
		return QJsonObject();
	}

	if (!m_userSettingsInfoFactCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'm_userSettingsInfoFactCompPtr' was not set", "CUserSettingsControllerComp");
		return QJsonObject();
	}

	QByteArray languageId;

	// Get user-ID from GqlContext
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	QByteArray userId;
	if (gqlContextPtr != nullptr){
		const imtauth::IUserInfo* userInfoPtr = gqlContextPtr->GetUserInfo();
		if (userInfoPtr != nullptr){
			userId = userInfoPtr->GetId();
		}

		languageId = gqlContextPtr->GetLanguageId();
	}

	istd::TDelPtr<iprm::CParamsSet> paramsPtr = new imod::TModelWrap<iprm::CParamsSet>();

	iprm::CIdParam* languageIdParamPtr = new iprm::CIdParam();
	languageIdParamPtr->SetId(languageId);
	paramsPtr->SetEditableParameter("LanguageParam", languageIdParamPtr, true);

	imtauth::IUserSettingsSharedPtr userSettingsPtr;
	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!userId.isEmpty()){
		if (m_userSettingsCollectionCompPtr->GetObjectData(userId, dataPtr)){
			userSettingsPtr.SetCastedPtr(dataPtr);
		}
	}

	if (!userSettingsPtr.IsValid()){
		if (userId.isEmpty()){
			errorMessage = QStringLiteral("Unable to create representation for user settings. Error: User-ID is empty.");
			SendErrorMessage(0, errorMessage, "CUserSettingsControllerComp");

			return QJsonObject();
		}

		userSettingsPtr.FromUnique(m_userSettingsInfoFactCompPtr.CreateInstance());
		Q_ASSERT(userSettingsPtr.IsValid());
		if (!userSettingsPtr.IsValid()){
			errorMessage = QStringLiteral("Unable to create representation for user settings. Error: User settings is invalid.");
			SendErrorMessage(0, errorMessage, "CUserSettingsControllerComp");

			return QJsonObject();
		}

		userSettingsPtr->SetUserId(userId);
	}

	iprm::IParamsSet* paramSetPtr = userSettingsPtr->GetSettings();
	Q_ASSERT(paramSetPtr != nullptr);
	if (paramSetPtr == nullptr){
		errorMessage = QStringLiteral("Unable to create representation for user settings. Error: Params set from user settings is invalid.");
		SendErrorMessage(0, errorMessage, "CUserSettingsControllerComp");

		return QJsonObject();
	}

	QJsonObject dataModel;
	bool result = m_userSettingsRepresentationControllerCompPtr->GetRepresentationFromDataModel(*paramSetPtr, dataModel, paramsPtr.GetPtr());
	if (!result){
		errorMessage = QStringLiteral("Unable to create representation for user settings.");
		SendErrorMessage(0, errorMessage, "CUserSettingsControllerComp");

		return QJsonObject();
	}

	QJsonObject rootObj;
	rootObj.insert(QStringLiteral("data"), dataModel);

	return rootObj;
}


bool CUserSettingsControllerComp::UpdateModelFromRepresentation(
			const imtgql::CGqlRequest& request,
			const QJsonObject& representation) const
{
	if (!m_userSettingsRepresentationControllerCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'm_userSettingsRepresentationControllerCompPtr' was not set", "CUserSettingsControllerComp");
		return false;
	}

	if (!m_userSettingsCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'm_userSettingsCollectionCompPtr' was not set", "CUserSettingsControllerComp");
		return false;
	}

	if (!m_userSettingsInfoFactCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'm_userSettingsInfoFactCompPtr' was not set", "CUserSettingsControllerComp");
		return false;
	}

	// Get user-ID from GqlContext
	const imtgql::IGqlContext* gqlContextPtr = request.GetRequestContext();
	QByteArray userId;
	if (gqlContextPtr != nullptr){
		const imtauth::IUserInfo* userInfoPtr = gqlContextPtr->GetUserInfo();
		if (userInfoPtr != nullptr){
			userId = userInfoPtr->GetId();
		}
	}

	if (userId.isEmpty()){
		SendErrorMessage(0, QStringLiteral("Unable to update model from representation. User-ID is empty!"));

		return false;
	}

	imtauth::IUserSettingsSharedPtr userSettingsPtr;
	imtbase::IObjectCollection::DataPtr dataPtr;
	if (m_userSettingsCollectionCompPtr->GetObjectData(userId, dataPtr)){
		userSettingsPtr.SetCastedPtr(dataPtr);
	}

	if (!userSettingsPtr.IsValid()){
		userSettingsPtr.FromUnique(m_userSettingsInfoFactCompPtr.CreateInstance());
		if (!userSettingsPtr.IsValid()){
			SendErrorMessage(0, QStringLiteral("The settings of the user '%1' could not be created").arg(QString::fromUtf8(userId)), "CUserSettingsControllerComp");

			return false;
		}

		userSettingsPtr->SetUserId(userId);
	}

	iprm::IParamsSet* paramSetPtr = userSettingsPtr->GetSettings();
	Q_ASSERT(paramSetPtr != nullptr);
	if (paramSetPtr == nullptr){
		SendErrorMessage(0, QStringLiteral("Unable to get setting from user: '%1'.").arg(userId));

		return false;
	}

	if (!m_userSettingsRepresentationControllerCompPtr->GetDataModelFromRepresentation(representation, *paramSetPtr)){
		return false;
	}

	imtbase::IObjectCollection::DataPtr existingDataPtr;
	const bool isStored = m_userSettingsCollectionCompPtr->GetObjectData(userId, existingDataPtr)
				? m_userSettingsCollectionCompPtr->SetObjectData(userId, *userSettingsPtr)
				: !m_userSettingsCollectionCompPtr->InsertNewObject("UserSettings", "", "", userSettingsPtr.GetPtr(), userId).isEmpty();
	if (!isStored){
		SendErrorMessage(0, QStringLiteral("The settings of the user '%1' could not be stored").arg(QString::fromUtf8(userId)), "CUserSettingsControllerComp");
	}

	return isStored;
}


} // namespace imtservergql

