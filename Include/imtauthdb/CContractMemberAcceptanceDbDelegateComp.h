// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauth/IContractMemberAcceptance.h>
#include <imtauthdb/CSerializedObjectDbDelegateCompBase.h>


namespace imtauthdb
{


/**
	SQL delegate of the answers of the users of the groups to the internal contracts.
*/
class CContractMemberAcceptanceDbDelegateComp: public CSerializedObjectDbDelegateCompBase
{
public:
	typedef CSerializedObjectDbDelegateCompBase BaseClass;

	I_BEGIN_COMPONENT(CContractMemberAcceptanceDbDelegateComp)
		I_ASSIGN(m_dataFactoryCompPtr, "AcceptanceFactory", "Factory of the stored objects", true, "ContractMemberAcceptance");
	I_END_COMPONENT

protected:
	// reimplemented (imtauthdb::CSerializedObjectDbDelegateCompBase)
	virtual istd::IChangeableUniquePtr CreateDataObject() const override;
	virtual bool GetColumns(const istd::IChangeable& object, Columns& columns) const override;

private:
	I_FACT(imtauth::IContractMemberAcceptance, m_dataFactoryCompPtr);
};


} // namespace imtauthdb


