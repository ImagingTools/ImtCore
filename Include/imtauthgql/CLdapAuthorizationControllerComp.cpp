// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CLdapAuthorizationControllerComp.h>


// Windows includes
#ifdef Q_OS_WIN
#include <windows.h>
#include <LMaccess.h>
#include <Lmapibuf.h>
#pragma comment(lib, "netapi32.lib")
#endif

// Qt includes
#include <QtCore/QMutexLocker>

// ACF includes
#include <iprm/CTextParam.h>
#include <iprm/CParamsSet.h>
#include <iprm/CEnableableParam.h>

// ImtCore includes
#include <imtauth/CollectionSelection.h>
#include <imtauth/UserIdentifiers.h>
#include <imtauth/CRoleDocumentValidatorComp.h>
#include <imtauth/CUserInfo.h>
#include <imtauth/CLdapUserCollectionControllerComp.h>
#include <imtbase/CComplexCollectionFilter.h>
#include <imtbase/COperationContext.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Authorization.h>


namespace imtauthgql
{


// protected methods

QByteArray CLdapAuthorizationControllerComp::CheckExistsRole(const QByteArray& productId, RoleType roleType) const
{
	if (!m_roleCollectionCompPtr.IsValid()){
		return QByteArray();
	}

	const QByteArray productColumn = QByteArrayLiteral("ProductId");
	const QByteArray roleTypeColumn = roleType == RT_DEFAULT ? QByteArrayLiteral("IsDefault") : QByteArrayLiteral("IsGuest");

	imtauth::CollectionSelection::FilterExpression expression = imtauth::CollectionSelection::ColumnEquals(productColumn, productId);
	expression.fieldFilters << imtauth::CollectionSelection::FieldFilter(roleTypeColumn, true);

	QByteArray retVal;
	const bool isRead = imtauth::CollectionSelection::ReadObjects(
				*m_roleCollectionCompPtr,
				expression,
				[&](const QByteArray& roleId, const imtbase::IObjectCollection::DataPtr& roleDataPtr){
					const imtauth::IRole* roleInfoPtr = dynamic_cast<const imtauth::IRole*>(roleDataPtr.GetPtr());
					if (roleInfoPtr == nullptr){
						return false;
					}

					const bool isOfType = roleType == RT_DEFAULT ? roleInfoPtr->IsDefault() : roleInfoPtr->IsGuest();
					if (retVal.isEmpty() && isOfType && roleInfoPtr->GetProductId() == productId){
						retVal = roleId;
					}

					return true;
				},
				{productColumn, roleTypeColumn});
	if (!isRead && retVal.isEmpty()){
		SendWarningMessage(0, QStringLiteral("The LDAP system roles could not be read"), "CLdapAuthorizationControllerComp");
	}

	return retVal;
}


QByteArray CLdapAuthorizationControllerComp::EnsureRoleExists(
	const QByteArray& productId,
	RoleType roleType,
	const QByteArray& roleId,
	const QString& roleName,
	const QString& description) const
{
	// Guard the lookup and the insert against the role collection as one critical
	// section, so concurrent first-logins cannot both read a missing role and each
	// write a duplicate for the same product.
	QMutexLocker locker(&m_roleCollectionMutex);

	QByteArray existingRoleId = CheckExistsRole(productId, roleType);
	if (!existingRoleId.isEmpty()){
		return existingRoleId;
	}

	QString errorMessage;
	if (!m_roleCollectionCompPtr.IsValid() || !imtauth::CRoleDocumentValidatorComp::CheckRoleIdUnique(
				*m_roleCollectionCompPtr, QByteArray(), roleId, productId, QByteArray(), imtbase::TT_ORGANIZATION, errorMessage)){
		SendWarningMessage(0, QStringLiteral("The LDAP system role could not be created because its identifier is unavailable"));
		return QByteArray();
	}

	return InsertNewIdentifiableRoleInfo(
		roleId,
		roleName,
		description,
		productId,
		roleType == RT_DEFAULT,
		roleType == RT_GUEST);
}


QByteArray CLdapAuthorizationControllerComp::InsertNewIdentifiableRoleInfo(
	const QByteArray& roleId,
	const QString& roleName,
	const QString& description,
	const QByteArray& productId,
	bool isDefault,
	bool isGuest) const
{
	istd::TDelPtr<imtauth::CIdentifiableRoleInfo> roleInfoPtr = new imtauth::CIdentifiableRoleInfo();
	if (!roleInfoPtr.IsValid()){
		return QByteArray();
	}

	QByteArray objectId = QUuid::createUuid().toString(QUuid::WithoutBraces).toUtf8();
	roleInfoPtr->SetObjectUuid(objectId);
	roleInfoPtr->SetRoleId(roleId);
	roleInfoPtr->SetRoleName(roleName);
	roleInfoPtr->SetRoleDescription(description);
	roleInfoPtr->SetDefault(isDefault);
	roleInfoPtr->SetGuest(isGuest);
	roleInfoPtr->SetProductId(productId);

	QByteArray result = m_roleCollectionCompPtr->InsertNewObject(
		QByteArrayLiteral("Role"),
		roleInfoPtr->GetRoleName(),
		roleInfoPtr->GetRoleDescription(),
		roleInfoPtr.GetPtr(),
		objectId);

	if (result.isEmpty()){
		return QByteArray();
	}

	return objectId;
}


istd::TUniqueInterfacePtr<imtauth::IUserInfo> CLdapAuthorizationControllerComp::CreateUserInfoFromLdapUser(const QByteArray& ldapUserId) const
{
#ifdef Q_OS_WIN
	LPUSER_INFO_3 userInfo3BufPtr = NULL;

	QByteArray domain = ".";
	QByteArray username = ldapUserId;

	QByteArrayList data = ldapUserId.split('\\');
	if (data.size() >= 2){
		domain = data[0];
		username = data[1];
	}

	// Get the computer name of a DC for the specified domain.
	LPBYTE computerName;
	NetGetDCName(NULL, qUtf16Printable(domain), &computerName);

	NetUserGetInfo((LPWSTR)computerName, qUtf16Printable(ldapUserId), 3, (LPBYTE *)&userInfo3BufPtr);

	if (userInfo3BufPtr != nullptr){
		istd::TDelPtr<imtauth::CIdentifiableUserInfo> userInfoPtr;
		userInfoPtr.SetPtr(new imtauth::CIdentifiableUserInfo);

		userInfoPtr->SetObjectUuid(QUuid::createUuid().toByteArray(QUuid::WithoutBraces));

		imtauth::IUserInfo::SystemInfo systemInfo;
		systemInfo.systemId = *m_systemIdAttrPtr;
		systemInfo.systemName = "LDAP";

		userInfoPtr->AddToSystem(systemInfo);
		userInfoPtr->SetId(ldapUserId);

		QByteArray sid = imtauth::CLdapUserCollectionControllerComp::GetSidForUser(ldapUserId);
		userInfoPtr->SetSid(sid);

		QByteArray password = QString::fromWCharArray(userInfo3BufPtr->usri3_password).toUtf8();
		userInfoPtr->SetPasswordHash(password);

		QString name = QString::fromWCharArray(userInfo3BufPtr->usri3_full_name);
		if (!name.isEmpty()){
			userInfoPtr->SetName(name);
		}
		else{
			userInfoPtr->SetName(ldapUserId);
		}

		QString description = QString::fromWCharArray(userInfo3BufPtr->usri3_comment);
		userInfoPtr->SetDescription(description);

		QString email = imtauth::CLdapUserCollectionControllerComp::GetEmailForUser(ldapUserId);
		if (!email.isEmpty()){
			userInfoPtr->SetMail(email);
		}

		NetApiBufferFree(userInfo3BufPtr);

		return userInfoPtr.PopPtr();
	}

#else
	Q_UNUSED(ldapUserId)
#endif

	return nullptr;
}


QByteArray CLdapAuthorizationControllerComp::GetUserObjectIdBySid(const QByteArray& sid, bool* isReadPtr) const
{
	if (isReadPtr != nullptr){
		*isReadPtr = true;
	}

	if (sid.isEmpty()){
		return QByteArray();
	}

	const QByteArray sidColumn = QByteArrayLiteral("Sid");

	QByteArray retVal;
	const bool isRead = imtauth::CollectionSelection::ReadObjects(
				*m_userCollectionCompPtr,
				imtauth::CollectionSelection::ColumnEquals(sidColumn, sid),
				[&](const QByteArray& userId, const imtbase::IObjectCollection::DataPtr& dataPtr){
					const imtauth::IUserInfo* userInfoPtr = dynamic_cast<const imtauth::IUserInfo*>(dataPtr.GetPtr());
					if (userInfoPtr == nullptr){
						return false;
					}

					if (retVal.isEmpty() && userInfoPtr->GetSid() == sid){
						retVal = userId;
					}

					return true;
				},
				{sidColumn});
	if (isReadPtr != nullptr){
		*isReadPtr = isRead || !retVal.isEmpty();
	}

	return retVal;
}


sdl::V1_0::imtauth::CAuthorizationPayload CLdapAuthorizationControllerComp::OnAuthorization(
			const sdl::V1_0::imtauth::CAuthorizationGqlRequest& authorizationRequest,
			const imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	if (m_enableableParamCompPtr.IsValid()){
		bool enabled = m_enableableParamCompPtr->IsEnabled();
		if (enabled){

			sdl::V1_0::imtauth::AuthorizationRequestArguments arguments = authorizationRequest.GetRequestedArguments();
			if (!arguments.input.has_value()){
				errorMessage = QStringLiteral("The input is required");
				return sdl::V1_0::imtauth::CAuthorizationPayload();
			}

			sdl::V1_0::imtauth::CAuthorizationInput inputArgument = *arguments.input;

			const QByteArray languageId = gqlRequest.GetRequestContext() != nullptr ? gqlRequest.GetRequestContext()->GetLanguageId() : QByteArray();
			if (!IsSystemUseNotificationAccepted(inputArgument.systemUseNotificationAccepted, languageId, errorMessage)){
				return sdl::V1_0::imtauth::CAuthorizationPayload();
			}

			QByteArray login;
			if (inputArgument.login){
				login = inputArgument.login->toUtf8();
			}

			QByteArray productId;
			if (inputArgument.productId){
				productId = *inputArgument.productId;
			}

			QByteArray password;
			if (inputArgument.password){
				password = inputArgument.password->toUtf8();
			}

			bool ok = CheckCredential(*m_systemIdAttrPtr, login, password);
			if (ok){
				// Only after the password: a sign-in with a wrong one must not search the users by SID
				QByteArray userObjectId = GetUserObjectId(login);

				// If user not found by login name, try to find by SID
				// This handles the case where user logged in with a different login format
				if (userObjectId.isEmpty()){
					bool isRead = true;
					userObjectId = GetUserObjectIdBySid(imtauth::CLdapUserCollectionControllerComp::GetSidForUser(login), &isRead);
					if (!isRead){
						// Unknown is not "no such user": the sign-in would create a second account
						errorMessage = QStringLiteral("The user cannot be read at the moment. Please try again later.");
						SendWarningMessage(0, QStringLiteral("The LDAP sign-in was refused because the users could not be read"), "CLdapAuthorizationControllerComp");

						return sdl::V1_0::imtauth::CAuthorizationPayload();
					}
				}

				EnsureRoleExists(productId, RT_GUEST, "Guest", "Guest", "Guest role");

				QByteArray defaultRoleId = EnsureRoleExists(productId, RT_DEFAULT, "Default", "Default", "Default role");

				istd::TUniqueInterfacePtr<imtauth::CIdentifiableUserInfo> userInfoPtr;
				if (userObjectId.isEmpty()){
					userInfoPtr.MoveCastedPtr(CreateUserInfoFromLdapUser(login));
					if (!userInfoPtr.IsValid()){
						userInfoPtr.SetPtr(new imtauth::CIdentifiableUserInfo);
						userInfoPtr->SetObjectUuid(QUuid::createUuid().toByteArray(QUuid::WithoutBraces));
						userInfoPtr->SetId(login);
						userInfoPtr->SetName(login);

						QByteArray sid = imtauth::CLdapUserCollectionControllerComp::GetSidForUser(login);
						userInfoPtr->SetSid(sid);

						QString mail = imtauth::CLdapUserCollectionControllerComp::GetEmailForUser(login);
						userInfoPtr->SetMail(mail);
					}

					userObjectId = userInfoPtr->GetObjectUuid();

					// A local user whose login differs only in case is another account: no second one with that name
					if (!imtauth::UserIdentifiers::IsLoginAvailable(*m_userCollectionCompPtr, userInfoPtr->GetId(), userObjectId, errorMessage)){
						SendWarningMessage(0, QStringLiteral("The LDAP user was not created because its login is unavailable"), "CLdapAuthorizationControllerComp");

						return sdl::V1_0::imtauth::CAuthorizationPayload();
					}

					imtauth::IUserInfo::SystemInfo systemInfo;
					systemInfo.systemId = *m_systemIdAttrPtr;
					systemInfo.systemName = "LDAP";
					userInfoPtr->AddToSystem(systemInfo);

					// Without the role the user has no product yet, so the next sign-in assigns it
					if (!defaultRoleId.isEmpty()){
						userInfoPtr->AddRole(productId, defaultRoleId);
					}

					QByteArray retVal = m_userCollectionCompPtr->InsertNewObject("User", userInfoPtr->GetName(), "", userInfoPtr.GetPtr(), userObjectId);
					if (retVal.isEmpty()){
						errorMessage = QStringLiteral("Unable to insert LDAP user to the collection");
						return sdl::V1_0::imtauth::CAuthorizationPayload();
					}
				}
				else{
					imtbase::IObjectCollection::DataPtr dataPtr;
					if (m_userCollectionCompPtr->GetObjectData(userObjectId, dataPtr)){
						userInfoPtr.MoveCastedPtr(dataPtr.GetPtr()->CloneMe());
						if (userInfoPtr.IsValid()){
							// Reached only after CheckCredential succeeded, so naming the account state is safe.
							if (!userInfoPtr->IsEnabled()){
								return CreateAccountDisabledResponse(login);
							}

							bool needsUpdate = false;

							// Update login in case the user logged in with a different format
							if (userInfoPtr->GetId() != login){
								// The new login must not name another account, in any case (IEC 62443-4-2 CR 1.4). The
								// user was found by its SID, so a local "Admin" must not let it be renamed to "admin".
								if (!imtauth::UserIdentifiers::IsLoginAvailable(*m_userCollectionCompPtr, login, userObjectId, errorMessage)){
									SendWarningMessage(0, QStringLiteral("The LDAP user was not renamed because its login is unavailable"),
										"CLdapAuthorizationControllerComp");

									return sdl::V1_0::imtauth::CAuthorizationPayload();
								}

								userInfoPtr->SetId(login);
								needsUpdate = true;
							}

							// Ensure SID is set (may be empty for users created before SID support)
							if (userInfoPtr->GetSid().isEmpty()){
								QByteArray sid = imtauth::CLdapUserCollectionControllerComp::GetSidForUser(login);
								userInfoPtr->SetSid(sid);
								needsUpdate = true;
							}

							// Ensure email is set (may be empty for users created before email lookup)
							if (userInfoPtr->GetMail().isEmpty()){
								QString email = imtauth::CLdapUserCollectionControllerComp::GetEmailForUser(login);
								if (!email.isEmpty()){
									userInfoPtr->SetMail(email);
									needsUpdate = true;
								}
							}

							// Stored by earlier versions when the default role could not be created: it kept the user without the role
							if (userInfoPtr->RemoveRole(productId, QByteArray())){
								needsUpdate = true;
							}

							QByteArrayList products = userInfoPtr->GetProducts();
							if (!products.contains(productId) && !defaultRoleId.isEmpty()){
								userInfoPtr->AddRole(productId, defaultRoleId);
								needsUpdate = true;
							}

							if (needsUpdate){
								imtbase::IOperationContext::IdentifableObjectInfo ownerInfo;
								ownerInfo.id = userObjectId;
								ownerInfo.name = userInfoPtr->GetName();
								imtbase::COperationContext operationContext;
								operationContext.SetOperationOwnerId(ownerInfo);

								if (!m_userCollectionCompPtr->SetObjectData(userObjectId, *userInfoPtr.GetPtr(), istd::IChangeable::CM_WITHOUT_REFS, &operationContext)){
									SendWarningMessage(
										0,
										QStringLiteral("Unable to update user data for user '%1'").arg(userObjectId),
										"CLdapAuthorizationControllerComp");
								}
							}
						}
					}
				}

				if (userInfoPtr.IsValid()){
					userInfoPtr->SetId(login);

					// The LDAP password is the first factor only: the second one is checked like for local accounts
					const QByteArray mfaCode = inputArgument.mfaCode ? inputArgument.mfaCode->toUtf8() : QByteArray();
					const QByteArray languageId = gqlRequest.GetRequestContext() != nullptr ? gqlRequest.GetRequestContext()->GetLanguageId() : QByteArray();
					sdl::V1_0::imtauth::CAuthorizationPayload mfaPayload;
					if (!CheckSecondFactor(userObjectId, *userInfoPtr.GetPtr(), login, mfaCode, languageId, mfaPayload, errorMessage)){
						return mfaPayload;
					}

					sdl::V1_0::imtauth::CAuthorizationPayload retVal;
					retVal = CreateAuthorizationSuccessfulResponse(*userInfoPtr.GetPtr(), *m_systemIdAttrPtr, productId, errorMessage);

					return retVal;
				}

				sdl::V1_0::imtauth::CAuthorizationPayload retVal;
				retVal = CreateInvalidLoginOrPasswordResponse(login, errorMessage);

				return retVal;
			}
		}
	}

	return BaseClass::OnAuthorization(authorizationRequest, gqlRequest, errorMessage);
}


} // namespace imtauthgql


