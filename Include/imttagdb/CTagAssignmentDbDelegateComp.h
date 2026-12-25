// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtdb/CSqlDatabaseObjectDelegateCompBase.h>
#include <imttag/ITagAssignment.h>
#include <imttag/ITagUsageCounter.h>


namespace imttagdb
{


class CTagAssignmentDbDelegateComp:
			public imtdb::CSqlDatabaseObjectDelegateCompBase,
			virtual public imttag::ITagUsageCounter
{
public:
	typedef imtdb::CSqlDatabaseObjectDelegateCompBase BaseClass;

	I_BEGIN_COMPONENT(CTagAssignmentDbDelegateComp)
		I_REGISTER_INTERFACE(imttag::ITagUsageCounter);
		I_ASSIGN(m_assignmentFactCompPtr, "AssignmentFactory", "Factory of tag assignments", true, "AssignmentFactory");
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
	virtual QByteArray CreateDeleteObjectSetQuery(
				const imtbase::IObjectCollection& collection,
				const iprm::IParamsSet* paramsPtr = nullptr,
				const imtbase::IOperationContext* operationContextPtr = nullptr) const override;

	// reimplemented (imttag::ITagUsageCounter)
	virtual bool CountTagUsages(const QByteArrayList& tagIds, const QByteArray& tenantId, QMap<QByteArray, int>& counts) const override;

private:
	I_FACT(imttag::ITagAssignment, m_assignmentFactCompPtr);
};


} // namespace imttagdb


