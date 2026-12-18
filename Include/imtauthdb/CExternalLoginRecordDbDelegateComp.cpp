// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CExternalLoginRecordDbDelegateComp.h>


// ImtCore includes
#include <imtauth/CExternalLoginRecordStore.h>


namespace imtauthdb
{


// protected methods

// reimplemented (CSerializedObjectDbDelegateCompBase)

istd::IChangeableUniquePtr CExternalLoginRecordDbDelegateComp::CreateDataObject() const
{
	return istd::IChangeableUniquePtr(new imtauth::CExternalLoginRecord);
}


bool CExternalLoginRecordDbDelegateComp::GetColumns(const istd::IChangeable& object, Columns& columns) const
{
	const imtauth::CExternalLoginRecord* recordPtr = dynamic_cast<const imtauth::CExternalLoginRecord*>(&object);
	if (recordPtr == nullptr){
		return false;
	}

	columns.append({QStringLiteral("Kind"), TextLiteral(QString::fromUtf8(recordPtr->GetKind()))});
	columns.append({QStringLiteral("LookupKey"), TextLiteral(QString::fromUtf8(recordPtr->GetLookupKey()))});
	columns.append({QStringLiteral("ExpiresAt"), TextLiteral(QString::fromLatin1(imtauth::CExternalLoginRecordStore::FormatTime(recordPtr->GetExpiresAt())))});

	return true;
}


} // namespace imtauthdb


