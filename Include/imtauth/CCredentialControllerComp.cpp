// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CCredentialControllerComp.h>


// ACF includes
#include <iprm/CParamsSet.h>
#include <iprm/CTextParam.h>

// ImtCore includes
#include <imtauth/IUserInfo.h>
#include <imtauth/PasswordHashUtils.h>
#include <imtbase/CComplexCollectionFilter.h>


namespace imtauth
{


// protected methods

// reimplemented (iser::ICredentialController)

bool CCredentialControllerComp::CheckCredential(const QByteArray& login, const QByteArray& password) const
{
	if (!m_userCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'UserCollection' was not set", "CCredentialControllerComp");
		return false;
	}

	if (!m_passwordHasherCompPtr.IsValid() && !m_hashCalculatorCompPtr.IsValid()){
		Q_ASSERT_X(false, "Neither 'PasswordHasher' nor 'HashCalculator' was set", "CCredentialControllerComp");
		return false;
	}

	if (login.isEmpty() || password.isEmpty()){
		return false;
	}

	imtbase::CComplexCollectionFilter complexFilter;

	imtbase::IComplexCollectionFilter::FieldFilter fieldFilter;
	fieldFilter.fieldId = "Id";
	fieldFilter.filterValue = login;
	complexFilter.AddFieldFilter(fieldFilter);

	iprm::CParamsSet filterParam;
	filterParam.SetEditableParameter("ComplexFilter", &complexFilter);

	const imtbase::IObjectCollection::Ids userIds = m_userCollectionCompPtr->GetElementIds(0, -1, &filterParam);

	imtbase::IObjectCollection::DataPtr userDataPtr;
	const IUserInfo* userInfoPtr = nullptr;
	if (userIds.size() == 1 && m_userCollectionCompPtr->GetObjectData(userIds.first(), userDataPtr)){
		userInfoPtr = dynamic_cast<const IUserInfo*>(userDataPtr.GetPtr());
	}

	if (userInfoPtr == nullptr || userInfoPtr->GetId() != login){
		// An unknown login costs the same time as a known one, so the answer time does not tell which logins exist
		if (m_passwordHasherCompPtr.IsValid()){
			static const QByteArray s_dummyHash = m_passwordHasherCompPtr->HashPassword(QByteArrayLiteral("dummy password"));
			m_passwordHasherCompPtr->VerifyPassword(login, password, s_dummyHash);
		}

		return false;
	}

	const imtcrypt::IPasswordHasher::VerificationResult result = VerifyPasswordHash(
				m_passwordHasherCompPtr.GetPtr(),
				m_hashCalculatorCompPtr.GetPtr(),
				login,
				password,
				userInfoPtr->GetPasswordHash());
	if (!IsPasswordMatch(result)){
		return false;
	}

	if (result == imtcrypt::IPasswordHasher::VR_MATCH_NEEDS_REHASH && m_passwordHasherCompPtr.IsValid()){
		RenewPasswordHash(userIds.first(), *userDataPtr, password);
	}

	return true;
}


// private methods

void CCredentialControllerComp::RenewPasswordHash(const QByteArray& userObjectId, const istd::IChangeable& userData, const QByteArray& password) const
{
	const QByteArray newHash = m_passwordHasherCompPtr->HashPassword(password);
	if (newHash.isEmpty()){
		return;
	}

	istd::IChangeableUniquePtr userCopyPtr = userData.CloneMe();
	IUserInfo* userCopyInfoPtr = dynamic_cast<IUserInfo*>(userCopyPtr.GetPtr());
	if (userCopyInfoPtr == nullptr){
		return;
	}

	// The same password in a new format: not a password change, so neither the history nor the change time is touched
	userCopyInfoPtr->SetPasswordHash(newHash);
	m_userCollectionCompPtr->SetObjectData(userObjectId, *userCopyInfoPtr);
}


} // namespace imtauth


