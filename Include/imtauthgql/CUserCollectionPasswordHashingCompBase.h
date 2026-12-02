// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtcrypt/IHashGenerator.h>
#include <imtcrypt/IPasswordHasher.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Users_fwd.h>


namespace imtauthgql
{


/**
	Password hashing references of the user collection controller: one component function can hold only a limited
	number of static objects (MSVC C2603), and the controller reached it.
*/
class CUserCollectionPasswordHashingCompBase: public sdl::V1_0::imtauth::CUserCollectionControllerCompBase
{
public:
	typedef sdl::V1_0::imtauth::CUserCollectionControllerCompBase BaseClass;

	I_BEGIN_BASE_COMPONENT(CUserCollectionPasswordHashingCompBase);
		I_ASSIGN(m_hashCalculatorCompPtr, "HashCalculator", "Generator of the hashes of the older format (MD5 of login and password), used without a password hasher", false, "HashCalculator");
		I_ASSIGN(m_passwordHasherCompPtr, "PasswordHasher", "Password hashing (salted PBKDF2) of new passwords", false, "PasswordHasher");
	I_END_COMPONENT;

protected:
	I_REF(imtcrypt::IHashGenerator, m_hashCalculatorCompPtr);
	I_REF(imtcrypt::IPasswordHasher, m_passwordHasherCompPtr);
};


} // namespace imtauthgql


