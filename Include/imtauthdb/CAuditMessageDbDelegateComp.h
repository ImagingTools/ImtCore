// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauth/IAuditMessage.h>
#include <imtauthdb/CSerializedObjectDbDelegateCompBase.h>


namespace imtauthdb
{


/**
	SQL delegate of the audit log (\see imtauth::CAuditLogComp): a message is stored serialized, beside the columns it
	is selected by (\see imtauth::AuditMessageFields). The text filter looks for the text in the columns that hold text,
	ignoring the case of ASCII letters on every database.
*/
class CAuditMessageDbDelegateComp: public CSerializedObjectDbDelegateCompBase
{
public:
	typedef CSerializedObjectDbDelegateCompBase BaseClass;

	I_BEGIN_COMPONENT(CAuditMessageDbDelegateComp)
		I_ASSIGN(m_dataFactoryCompPtr, "MessageFactory", "Factory of the stored messages", true, "AuditMessage");
	I_END_COMPONENT

protected:
	// reimplemented (imtauthdb::CSerializedObjectDbDelegateCompBase)
	virtual istd::IChangeableUniquePtr CreateDataObject() const override;
	virtual bool GetColumns(const istd::IChangeable& object, Columns& columns) const override;

	// reimplemented (imtdb::CSqlDatabaseObjectDelegateCompBase)
	virtual bool CreateTextFilterQuery(const imtbase::IComplexCollectionFilter& collectionFilter, QString& textFilterQuery) const override;
	virtual QString GetCreationTimeColumn() const override;

private:
	I_FACT(imtauth::IAuditMessage, m_dataFactoryCompPtr);
};


} // namespace imtauthdb


