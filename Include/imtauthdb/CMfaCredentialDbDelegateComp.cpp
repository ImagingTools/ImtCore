// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CMfaCredentialDbDelegateComp.h>


namespace imtauthdb
{


// protected methods

// reimplemented (imtauthdb::CSerializedObjectDbDelegateCompBase)

istd::IChangeableUniquePtr CMfaCredentialDbDelegateComp::CreateDataObject() const
{
	istd::TUniqueInterfacePtr<imtauth::IMfaCredential> objectPtr = m_dataFactoryCompPtr.CreateInstance();

	return objectPtr;
}


bool CMfaCredentialDbDelegateComp::GetColumns(const istd::IChangeable& object, Columns& columns) const
{
	const imtauth::IMfaCredential* credentialPtr = dynamic_cast<const imtauth::IMfaCredential*>(&object);
	if (credentialPtr == nullptr){
		return false;
	}

	columns.append({QStringLiteral("UserId"), TextLiteral(QString::fromUtf8(credentialPtr->GetUserId()))});
	columns.append({QStringLiteral("EnrolledAt"), TimeLiteral(credentialPtr->GetEnrolledAt())});

	return true;
}


} // namespace imtauthdb


