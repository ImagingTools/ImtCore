// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CUserDocumentValidatorComp.h>


// ACF includes
#include <iprm/CParamsSet.h>
#include <iprm/CTextParam.h>

// ImtCore includes
#include <imtauth/IUserInfo.h>
#include <imtauth/UserIdentifiers.h>
#include <imtbase/CComplexCollectionFilter.h>
#include <imtdoc/imtdoc.h>


namespace imtauth
{


bool CUserDocumentValidatorComp::ValidateDocumentData(
			const istd::IChangeable& document,
			QString& errorMessage,
			const iprm::IParamsSet* validationParams,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	const QByteArray objectId = imtdoc::GetObjectIdFromParams(validationParams);

	const imtauth::IUserInfo* userInfoPtr = dynamic_cast<const imtauth::IUserInfo*>(&document);
	if (userInfoPtr == nullptr){
		errorMessage = QStringLiteral("Invalid document type for user validation");
		return false;
	}

	const QByteArray username = userInfoPtr->GetId();
	if (username.isEmpty()){
		errorMessage = QStringLiteral("Username can't be empty!");
		return false;
	}

	const QString name = userInfoPtr->GetName();
	if (name.isEmpty()){
		errorMessage = QStringLiteral("Name cannot be empty");
		return false;
	}

	// An account of the internal system logs in with its password.
	for (const imtauth::IUserInfo::SystemInfo& systemInfo : userInfoPtr->GetSystemInfos()){
		if (systemInfo.enabled && systemInfo.systemId.isEmpty() && userInfoPtr->GetPasswordHash().isEmpty()){
			errorMessage = QStringLiteral("Password cannot be empty");
			return false;
		}
	}

	if (!m_userCollectionCompPtr.IsValid()){
		errorMessage = QStringLiteral("User collection is not configured");
		return false;
	}

	// The login is unique without regard to case (IEC 62443-4-2 CR 1.4)
	if (!UserIdentifiers::IsLoginAvailable(*m_userCollectionCompPtr, username, objectId, errorMessage)){
		return false;
	}

	// An e-mail names one account, so it can sign in and recover the password
	if (!UserIdentifiers::IsMailAvailable(*m_userCollectionCompPtr, userInfoPtr->GetMail(), objectId, errorMessage)){
		return false;
	}

	return true;
}


} // namespace imtauth
