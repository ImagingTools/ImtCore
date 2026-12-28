// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauth/COAuthRecord.h>
#include <imtauthdb/CSerializedObjectDbDelegateCompBase.h>


namespace imtauthdb
{


/**
	SQL delegate of the records of the OAuth authorization server (tables "OAuthClients" and "OAuthGrants").
	The record is stored serialized in "Data"; the fields named in IndexedFields are copied into the columns of the
	same name with an upper case first letter (e.g. "userId" into "UserId"), so they can be selected.
	Secrets are not stored: the records hold only their hashes.

	\ingroup imtauthdb
*/
class COAuthRecordDbDelegateComp: public CSerializedObjectDbDelegateCompBase
{
public:
	typedef CSerializedObjectDbDelegateCompBase BaseClass;

	I_BEGIN_COMPONENT(COAuthRecordDbDelegateComp)
		I_ASSIGN(m_recordFactoryCompPtr, "RecordFactory", "Factory of the stored records", true, "OAuthRecord");
		I_ASSIGN_MULTI_0(m_indexedFieldsAttrPtr, "IndexedFields", "Fields of the record copied into columns", false);
	I_END_COMPONENT

protected:
	// reimplemented (CSerializedObjectDbDelegateCompBase)
	virtual istd::IChangeableUniquePtr CreateDataObject() const override;
	virtual bool GetColumns(const istd::IChangeable& object, Columns& columns) const override;

	// reimplemented (imtdb::CSqlDatabaseObjectDelegateCompBase)
	virtual bool CreateTableIfNeeded() override;

private:
	static QString GetColumnName(const QByteArray& field);

private:
	I_FACT(iser::ISerializable, m_recordFactoryCompPtr);
	I_MULTIATTR(QByteArray, m_indexedFieldsAttrPtr);
};


} // namespace imtauthdb


