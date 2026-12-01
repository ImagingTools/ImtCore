// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauth/IMfaCredential.h>
#include <imtauthdb/CSerializedObjectDbDelegateCompBase.h>


namespace imtauthdb
{


/**
	SQL delegate of the second factors of the users (table MfaCredentials), stored under the object ID of the user.
	The secret in the data is encrypted with the key of the server, which is not in the database.
*/
class CMfaCredentialDbDelegateComp: public CSerializedObjectDbDelegateCompBase
{
public:
	typedef CSerializedObjectDbDelegateCompBase BaseClass;

	I_BEGIN_COMPONENT(CMfaCredentialDbDelegateComp)
		I_ASSIGN(m_dataFactoryCompPtr, "MfaCredentialFactory", "Factory of the stored second factors", true, "MfaCredential");
	I_END_COMPONENT

protected:
	// reimplemented (imtauthdb::CSerializedObjectDbDelegateCompBase)
	virtual istd::IChangeableUniquePtr CreateDataObject() const override;
	virtual bool GetColumns(const istd::IChangeable& object, Columns& columns) const override;

private:
	I_FACT(imtauth::IMfaCredential, m_dataFactoryCompPtr);
};


} // namespace imtauthdb


