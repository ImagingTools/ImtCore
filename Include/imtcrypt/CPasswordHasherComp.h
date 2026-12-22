// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <icomp/CComponentBase.h>

// ImtCore includes
#include <imtcrypt/CPasswordHasher.h>


namespace imtcrypt
{


/**
	Component of the password hashing (PBKDF2-HMAC-SHA256, see CPasswordHasher).

	\ingroup Cryptography
*/
class CPasswordHasherComp:
			public icomp::CComponentBase,
			public CPasswordHasher
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CPasswordHasherComp);
		I_REGISTER_INTERFACE(IPasswordHasher);
		I_ASSIGN(m_iterationsAttrPtr, "Iterations", "PBKDF2 iterations of new hashes; at least 100000, default 600000. Hashes with fewer are renewed at the next sign-in", true, DEFAULT_ITERATIONS);
		I_ASSIGN(m_maxParallelDerivationsAttrPtr, "MaxParallelDerivations", "Highest number of key derivations running at the same time, further sign-ins wait; 0 = half of the cores", true, 0);
		I_ASSIGN(m_legacyHashGeneratorCompPtr, "LegacyHashGenerator", "Generator of the hashes of the older format (MD5 of login and password), to verify and renew them", false, "HashCalculator");
	I_END_COMPONENT;

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override
	{
		BaseClass::OnComponentCreated();

		SetIterations(*m_iterationsAttrPtr);
		SetMaxParallelDerivations(*m_maxParallelDerivationsAttrPtr);
		SetLegacyHashGenerator(m_legacyHashGeneratorCompPtr.GetPtr());
	}

private:
	I_ATTR(int, m_iterationsAttrPtr);
	I_ATTR(int, m_maxParallelDerivationsAttrPtr);
	I_REF(IHashGenerator, m_legacyHashGeneratorCompPtr);
};


} // namespace imtcrypt


