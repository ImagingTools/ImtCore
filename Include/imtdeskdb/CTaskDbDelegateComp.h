// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtdesk/ITask.h>
#include <imtdb/CSqlDatabaseObjectDelegateCompBase.h>


namespace imtdeskdb
{


/**
	Database delegate of tasks: the "Tasks" table and the watchers in "TaskWatchers".

	The selection takes an optional "GroupFilter" (imtauth::IUserGroupFilter): with it only the tasks
	the user is responsible for, created or watches are selected.
*/
class CTaskDbDelegateComp: public imtdb::CSqlDatabaseObjectDelegateCompBase
{
public:
	typedef imtdb::CSqlDatabaseObjectDelegateCompBase BaseClass;

	I_BEGIN_COMPONENT(CTaskDbDelegateComp)
		I_ASSIGN(m_taskFactCompPtr, "TaskFactory", "Factory used for creation of new task instances", true, "TaskFactory");
	I_END_COMPONENT

	// reimplemented (imtdb::ISqlDatabaseObjectDelegate)
	virtual QByteArray GetSelectionQuery(
				const QByteArray& objectId = QByteArray(),
				int offset = -1,
				int count = -1,
				const iprm::IParamsSet* paramsPtr = nullptr) const override;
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
	virtual QByteArray CreateDeleteObjectsQuery(
				const imtbase::IObjectCollection& collection,
				const QByteArrayList& objectIds,
				const imtbase::IOperationContext* operationContextPtr) const override;
	virtual QByteArray CreateDeleteObjectSetQuery(
				const imtbase::IObjectCollection& collection,
				const iprm::IParamsSet* paramsPtr = nullptr,
				const imtbase::IOperationContext* operationContextPtr = nullptr) const override;
	virtual QByteArray CreateRenameObjectQuery(
				const imtbase::IObjectCollection& collection,
				const QByteArray& objectId,
				const QString& newObjectName,
				const imtbase::IOperationContext* operationContextPtr) const override;
	virtual QByteArray CreateDescriptionObjectQuery(
				const imtbase::IObjectCollection& collection,
				const QByteArray& objectId,
				const QString& description,
				const imtbase::IOperationContext* operationContextPtr) const override;
	virtual bool SetCollectionItemMetaInfoFromRecord(
				const QSqlRecord& record,
				idoc::IDocumentMetaInfo& metaInfo) const override;

protected:
	// reimplemented (imtdb::CSqlDatabaseObjectDelegateCompBase)
	virtual QString GetCreationTimeColumn() const override;

private:
	/**
		SQL literal of an id column: NULL for an empty id. False for an id the column cannot hold
		(not a UUID on PostgreSQL), so that a malformed value fails the save instead of being dropped.
	*/
	bool IdToSql(const QByteArray& id, QString& sqlValue) const;

	/**
		Statements that store the task row (without the id and creation columns) and its watchers.
		Empty if a value cannot be stored.
	*/
	QString CreateTaskValuesQuery(const imtdesk::ITask& task, const QString& taskId) const;

	QString CreateVisibilityCondition(const QByteArray& userId) const;

private:
	I_FACT(imtdesk::ITask, m_taskFactCompPtr);
};


} // namespace imtdeskdb


