// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtdb/CSqlDatabaseObjectDelegateCompBase.h>
#include <imtgeo/CAddressTypeInfo.h>


namespace imtgeo
{


class CAddressTypeDatabaseDelegateComp: public imtdb::CSqlDatabaseObjectDelegateCompBase
{
public:
	using BaseClass = imtdb::CSqlDatabaseObjectDelegateCompBase;

	I_BEGIN_COMPONENT(CAddressTypeDatabaseDelegateComp)
		I_ASSIGN(m_adrTypeInfoFactCompPtr, "AddressTypeInfo", "Factory used for creation of the new address type instance", true, "AddressTypeInfo");
	I_END_COMPONENT

	// reimplemented (imtdb::ISqlDatabaseObjectDelegate)
	virtual istd::IChangeableUniquePtr CreateObjectFromRecord(
				const QSqlRecord& record,
				const iprm::IParamsSet* dataConfigurationPtr = nullptr) const override;
	virtual NewObjectQuery CreateNewObjectQuery(
				const QByteArray& typeId,
				const QByteArray& proposedObjectId,
				const QString& objectName,
				const QString& objectDescription,
				const istd::IChangeable* valuePtr,
				const imtbase::IOperationContext* operationContextPtr) const override;
	virtual QByteArray CreateUpdateObjectQuery(
				const imtbase::IObjectCollection& collection,
				const QByteArray& objectId,
				const istd::IChangeable& object,
				const imtbase::IOperationContext* operationContextPtr,
				bool useExternDelegate = true) const override;
	virtual QByteArray GetObjectTypeId(
			const QByteArray& objectId) const override;

private:
	I_FACT(IAddressTypeInfo, m_adrTypeInfoFactCompPtr);
};


} // namespace imtgeo


