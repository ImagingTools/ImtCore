// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <icomp/CComponentBase.h>

// ImtCore includes
#include <imtbase/IObjectCollection.h>
#include <imtauth/ICredentialController.h>
#include <imtauth/IPasswordHashStore.h>
#include <imtcrypt/IHashGenerator.h>
#include <imtcrypt/IPasswordHasher.h>


namespace imtauth
{


/**
	Checks the password of a user of the user collection.
	With a password hasher the user is loaded and his stored hash verified; a hash of the older format (MD5 of login
	and password) or with weaker parameters is replaced by a new one after a successful check, through the password
	hash store, which replaces it in place and in all retained revisions. Without a password hash store the old hash
	is kept. Without a password hasher only hashes of the older format are compared.
*/
class CCredentialControllerComp:
			public icomp::CComponentBase,
			public imtauth::ICredentialController
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CCredentialControllerComp);
		I_REGISTER_INTERFACE(imtauth::ICredentialController);
		I_ASSIGN(m_hashCalculatorCompPtr, "HashCalculator", "Generator of the hashes of the older format (MD5 of login and password), used without a password hasher", false, "HashCalculator");
		I_ASSIGN(m_passwordHasherCompPtr, "PasswordHasher", "Password hashing (salted PBKDF2); verifies all formats and renews old hashes", false, "PasswordHasher");
		I_ASSIGN(m_passwordHashStoreCompPtr, "PasswordHashStore", "Store that replaces a renewed hash in place and in all retained revisions of the user; without it old hashes are not renewed", false, "PasswordHashStore");
		I_ASSIGN(m_userCollectionCompPtr, "UserCollection", "User collection", true, "UserCollection");
	I_END_COMPONENT;

protected:
	// reimplemented (iser::ICredentialController)
	virtual bool CheckCredential(const QByteArray& login, const QByteArray& password) const override;

private:
	/**
		Replace the verified hash by a new hash of the password after a successful check; a failure leaves the old hash,
		which still works.
	*/
	void RenewPasswordHash(const QByteArray& userObjectId, const QByteArray& oldHash, const QByteArray& password) const;

	I_REF(imtcrypt::IHashGenerator, m_hashCalculatorCompPtr);
	I_REF(imtcrypt::IPasswordHasher, m_passwordHasherCompPtr);
	I_REF(imtauth::IPasswordHashStore, m_passwordHashStoreCompPtr);
	I_REF(imtbase::IObjectCollection, m_userCollectionCompPtr);
};


} // namespace imtauth
