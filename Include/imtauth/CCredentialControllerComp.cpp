// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CCredentialControllerComp.h>


// ACF includes
#include <iprm/CParamsSet.h>
#include <iprm/CTextParam.h>

// ImtCore includes
#include <imtauth/IUserInfo.h>
#include <imtauth/PasswordHashUtils.h>
#include <imtbase/CComplexCollectionFilter.h>
#include <imtbase/IObjectCollectionCacheController.h>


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
		// An unknown login costs the same time as a known one, so the answer time does not tell which logins exist:
		// the hasher spends the work of a verification on a failure, also for an empty stored value
		if (m_passwordHasherCompPtr.IsValid()){
			m_passwordHasherCompPtr->VerifyPassword(login, password, QByteArray());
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

	if (result == imtcrypt::IPasswordHasher::VR_MATCH_NEEDS_REHASH){
		RenewPasswordHash(userIds.first(), userInfoPtr->GetPasswordHash(), password);
	}

	return true;
}


// private methods

void CCredentialControllerComp::RenewPasswordHash(const QByteArray& userObjectId, const QByteArray& oldHash, const QByteArray& password) const
{
	// Without a store that replaces the hash in place and in all retained revisions, the old hash is kept: a save of
	// the whole user could overwrite a concurrent change and would leave the old verifier in the retained revisions
	if (!m_passwordHasherCompPtr.IsValid() || !m_passwordHashStoreCompPtr.IsValid()){
		return;
	}

	const QByteArray newHash = m_passwordHasherCompPtr->HashPassword(password);
	if (newHash.isEmpty()){
		return;
	}

	// The same password in a new format: not a password change, so neither the history nor the change time is touched
	if (!m_passwordHashStoreCompPtr->ReplacePasswordHash(userObjectId, oldHash, newHash)){
		return;
	}

	// The stored data was changed past the collection: a cache in front of it must read it again
	imtbase::IObjectCollectionCacheController* cacheControllerPtr = dynamic_cast<imtbase::IObjectCollectionCacheController*>(m_userCollectionCompPtr.GetPtr());
	if (cacheControllerPtr != nullptr){
		cacheControllerPtr->InvalidateCache();
	}
}


} // namespace imtauth


