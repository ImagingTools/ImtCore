// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauth/IContractEventInfo.h>
#include <imtauthdb/CSerializedObjectDbDelegateCompBase.h>


namespace imtauthdb
{


/**
	SQL delegate of the journals of the contracts.
	Besides the contract, the organization, the kind and the time, the privacy, the other organization and the subject of
	a record are columns: a page of the journal and the lookup of a record are made in the database (CContractJournalComp).
	The columns are added to a table made before them and filled from the stored records once.
*/
class CContractEventDbDelegateComp: public CSerializedObjectDbDelegateCompBase
{
public:
	typedef CSerializedObjectDbDelegateCompBase BaseClass;

	I_BEGIN_COMPONENT(CContractEventDbDelegateComp)
		I_ASSIGN(m_dataFactoryCompPtr, "EventFactory", "Factory of the stored objects", true, "ContractEventInfo");
	I_END_COMPONENT

protected:
	// reimplemented (imtauthdb::CSerializedObjectDbDelegateCompBase)
	virtual istd::IChangeableUniquePtr CreateDataObject() const override;
	virtual bool GetColumns(const istd::IChangeable& object, Columns& columns) const override;

	// reimplemented (imtdb::CSqlDatabaseObjectDelegateCompBase)
	virtual bool CreateTableIfNeeded() override;

private:
	/**
		Adds the columns of the privacy, the other organization and the subject to a table made before them and fills them
		from the stored records, in one transaction; then the indexes of the pages and of the lookups.
	*/
	bool EnsureSelectionColumns();
	bool HasColumn(const QString& columnName) const;

	I_FACT(imtauth::IContractEventInfo, m_dataFactoryCompPtr);
};


} // namespace imtauthdb


