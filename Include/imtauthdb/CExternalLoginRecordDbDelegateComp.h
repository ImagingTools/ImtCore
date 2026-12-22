// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauth/CExternalLoginRecord.h>
#include <imtauthdb/CSerializedObjectDbDelegateCompBase.h>


namespace imtauthdb
{


/**
	SQL delegate of the pending external logins and the sessions opened with external accounts (table
	"ExternalLoginRecords"), shared by the instances of a server. The record is stored serialized in "Data"; its kind,
	lookup key and expiration are copied into the columns of the same name, so they can be selected. The expiration
	is sortable UTC text, as CExternalLoginRecordStore compares it.

	The records hold hashes of the state and of the account, the PKCE verifier and nonce of a pending login and the ID
	token of a session; the table should be readable by the server only.

	\ingroup imtauthdb
*/
class CExternalLoginRecordDbDelegateComp: public CSerializedObjectDbDelegateCompBase
{
public:
	typedef CSerializedObjectDbDelegateCompBase BaseClass;

	I_BEGIN_COMPONENT(CExternalLoginRecordDbDelegateComp)
	I_END_COMPONENT

protected:
	// reimplemented (CSerializedObjectDbDelegateCompBase)
	virtual istd::IChangeableUniquePtr CreateDataObject() const override;
	virtual bool GetColumns(const istd::IChangeable& object, Columns& columns) const override;
};


} // namespace imtauthdb


