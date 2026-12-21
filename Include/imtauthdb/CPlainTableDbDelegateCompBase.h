// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtdb/CSqlDatabaseObjectDelegateCompBase.h>


namespace imtauthdb
{


/**
	SQL delegate of a table with a row for each object: the meta-information of an object is a standard document
	meta-information, read from the columns of its row as that of a collection item. Of the columns only "CreatedAt" is
	read, as the creation time; a subclass with other columns reimplements SetCollectionItemMetaInfoFromRecord().
*/
class CPlainTableDbDelegateCompBase: public imtdb::CSqlDatabaseObjectDelegateCompBase
{
public:
	typedef imtdb::CSqlDatabaseObjectDelegateCompBase BaseClass;

	I_BEGIN_BASE_COMPONENT(CPlainTableDbDelegateCompBase)
	I_END_COMPONENT

	// reimplemented (imtdb::CSqlDatabaseObjectDelegateCompBase)
	virtual bool SetCollectionItemMetaInfoFromRecord(const QSqlRecord& record, idoc::IDocumentMetaInfo& metaInfo) const override;

protected:
	// reimplemented (imtdb::CSqlDatabaseObjectDelegateCompBase)
	virtual idoc::MetaInfoPtr CreateObjectMetaInfo(const QByteArray& typeId) const override;
	virtual bool SetObjectMetaInfoFromRecord(const QSqlRecord& record, idoc::IDocumentMetaInfo& metaInfo) const override;
};


} // namespace imtauthdb
