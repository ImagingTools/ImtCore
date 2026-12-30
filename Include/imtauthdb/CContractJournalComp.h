// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtauth/IContractJournal.h>
#include <imtdb/IDatabaseEngine.h>


namespace imtauthdb
{


/**
	The journals of the contracts read in the table of CContractEventDbDelegateComp: a page is cut and a record is looked
	for in the database, by the columns of the contract, the kind, the time and the privacy of the records.
*/
class CContractJournalComp:
			public ilog::CLoggerComponentBase,
			virtual public imtauth::IContractJournal
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CContractJournalComp);
		I_REGISTER_INTERFACE(imtauth::IContractJournal);
		I_ASSIGN(m_databaseEngineCompPtr, "DatabaseEngine", "Database of the journals", true, "DatabaseEngine");
		I_ASSIGN(m_tableNameAttrPtr, "TableName", "Table of the records of the journals", true, "TenantContractEvents");
		I_ASSIGN(m_eventFactoryCompPtr, "EventFactory", "Factory of the records read", true, "ContractEventInfo");
	I_END_COMPONENT;

	// reimplemented (imtauth::IContractJournal)
	virtual bool ListEvents(const imtauth::ContractEventListRequest& request, imtauth::ContractEventPage& page) const override;
	virtual bool FindEvent(
				const QByteArray& contractId,
				const QByteArray& tenantId,
				imtauth::IContractEventInfo::EventType eventType,
				const QByteArray& subjectId,
				bool& isFound) const override;

private:
	QString Table() const;
	bool IsPostgres() const;

	I_REF(imtdb::IDatabaseEngine, m_databaseEngineCompPtr);
	I_ATTR(QByteArray, m_tableNameAttrPtr);
	I_FACT(imtauth::IContractEventInfo, m_eventFactoryCompPtr);
};


} // namespace imtauthdb


