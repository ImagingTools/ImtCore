// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CContractMemberAcceptanceDbDelegateComp.h>


namespace imtauthdb
{


// protected methods

// reimplemented (imtauthdb::CSerializedObjectDbDelegateCompBase)

istd::IChangeableUniquePtr CContractMemberAcceptanceDbDelegateComp::CreateDataObject() const
{
	istd::TUniqueInterfacePtr<imtauth::IContractMemberAcceptance> objectPtr = m_dataFactoryCompPtr.CreateInstance();

	return objectPtr;
}


bool CContractMemberAcceptanceDbDelegateComp::GetColumns(const istd::IChangeable& object, Columns& columns) const
{
	const imtauth::IContractMemberAcceptance* acceptancePtr = dynamic_cast<const imtauth::IContractMemberAcceptance*>(&object);
	if (acceptancePtr == nullptr){
		return false;
	}

	columns.append({QStringLiteral("ContractId"), IdLiteral(acceptancePtr->GetContractId())});
	columns.append({QStringLiteral("UserId"), IdLiteral(acceptancePtr->GetUserId())});
	columns.append({QStringLiteral("IsAccepted"), NumberLiteral(acceptancePtr->IsAccepted() ? 1 : 0)});
	columns.append({QStringLiteral("AnsweredAt"), TimeLiteral(acceptancePtr->GetAnsweredAt())});

	return true;
}


} // namespace imtauthdb


