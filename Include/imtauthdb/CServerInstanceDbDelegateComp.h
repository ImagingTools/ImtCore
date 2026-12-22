// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauth/IServerInstance.h>
#include <imtauthdb/CSerializedObjectDbDelegateCompBase.h>


namespace imtauthdb
{


/**
	SQL delegate of the servers of products that registered themselves (table ServerInstances), stored under their instance ID.
	A list is filtered and sorted by the columns only, named as the fields of the server in any case (status or Status);
	a filter on another field finds nothing. The text is looked for in the names, the host and the client product, in any case.
	Without a sorting the servers that asked last come first.
*/
class CServerInstanceDbDelegateComp: public CSerializedObjectDbDelegateCompBase
{
public:
	typedef CSerializedObjectDbDelegateCompBase BaseClass;

	I_BEGIN_COMPONENT(CServerInstanceDbDelegateComp)
		I_ASSIGN(m_dataFactoryCompPtr, "ServerInstanceFactory", "Factory of the stored servers", true, "ServerInstance");
	I_END_COMPONENT

protected:
	// reimplemented (imtauthdb::CSerializedObjectDbDelegateCompBase)
	virtual istd::IChangeableUniquePtr CreateDataObject() const override;
	virtual bool GetColumns(const istd::IChangeable& object, Columns& columns) const override;

	// reimplemented (imtdb::CSqlDatabaseObjectDelegateCompBase)
	virtual bool CreateObjectFilterQuery(const imtbase::IComplexCollectionFilter& collectionFilter, QString& filterQuery) const override;
	virtual bool CreateTextFilterQuery(const imtbase::IComplexCollectionFilter& collectionFilter, QString& textFilterQuery) const override;
	virtual bool CreateSortQuery(const imtbase::IComplexCollectionFilter& collectionFilter, QString& sortQuery) const override;
	virtual QString GetCreationTimeColumn() const override;

private:
	/**
		The column of a field, empty for a field that is no column.
	*/
	static QString GetColumnName(const QByteArray& fieldId);

	/**
		Rename the fields of the expression to their columns.
		\return False if a field is no column.
	*/
	static bool MapExpression(imtbase::IComplexCollectionFilter::FilterExpression& expression);

private:
	I_FACT(imtauth::IServerInstance, m_dataFactoryCompPtr);
};


} // namespace imtauthdb


