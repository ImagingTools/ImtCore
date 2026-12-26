// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdeskdb/CTaskDbDelegateComp.h>


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QUuid>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlRecord>

// ACF includes
#include <iprm/TParamsPtr.h>

// ImtCore includes
#include <imtauth/IUserGroupFilter.h>
#include <imtbase/imtbase.h>
#include <imtdb/imtdb.h>


namespace imtdeskdb
{


namespace
{


// Invalid input is stored as NULL so a malformed client value cannot break the statement.
QString DateToSqlOrNull(const QString& isoValue)
{
	const QDateTime dateTime = QDateTime::fromString(isoValue, Qt::ISODateWithMs);
	if (!dateTime.isValid()){
		return QStringLiteral("NULL");
	}

	return QStringLiteral("'%1'").arg(dateTime.toUTC().toString(Qt::ISODateWithMs));
}



} // namespace


// reimplemented (imtdb::ISqlDatabaseObjectDelegate)

istd::IChangeableUniquePtr CTaskDbDelegateComp::CreateObjectFromRecord(
			const QSqlRecord& record,
			const iprm::IParamsSet* /*dataConfigurationPtr*/) const
{
	if (!m_databaseEngineCompPtr.IsValid() || !m_taskFactCompPtr.IsValid() || !record.contains("Id")){
		return nullptr;
	}

	const QByteArray taskId = imtdb::VariantToByteArray(record.value("Id"));
	QString taskIdSql;
	if (taskId.isEmpty() || !IdToSql(taskId, taskIdSql)){
		return nullptr;
	}

	// The watchers are part of the task: a task loaded without them would drop them on the next save.
	const QByteArray watchersQuery = QStringLiteral(R"(SELECT "UserId" FROM "TaskWatchers" WHERE "TaskId"=%1;)")
				.arg(taskIdSql).toUtf8();
	QSqlError watchersError;
	QSqlQuery watchersResult = m_databaseEngineCompPtr->ExecSqlQuery(watchersQuery, &watchersError);
	if (watchersError.type() != QSqlError::NoError){
		SendErrorMessage(0, QStringLiteral("Watchers of task '%1' could not be read: %2")
					.arg(QString::fromUtf8(taskId), watchersError.text()));
		return nullptr;
	}

	QByteArrayList watcherIds;
	while (watchersResult.next()){
		watcherIds << imtdb::VariantToByteArray(watchersResult.value(0));
	}

	istd::TUniqueInterfacePtr<imtdesk::ITask> taskPtr = m_taskFactCompPtr.CreateInstance();
	if (!taskPtr.IsValid()){
		return nullptr;
	}

	taskPtr->SetId(taskId);
	taskPtr->SetNumber(record.value("Number").toInt());
	taskPtr->SetTitle(record.value("Title").toString());
	taskPtr->SetDescription(record.value("Description").toString());
	taskPtr->SetTicketId(imtdb::VariantToByteArray(record.value("TicketId")));
	taskPtr->SetProjectId(record.value("ProjectId").toString().toUtf8());
	taskPtr->SetAssigneeId(imtdb::VariantToByteArray(record.value("AssigneeId")));
	taskPtr->SetWatcherIds(watcherIds);
	taskPtr->SetCreatorId(imtdb::VariantToByteArray(record.value("CreatorId")));
	taskPtr->SetStatus(static_cast<imtdesk::ITask::TaskStatus>(record.value("Status").toInt()));
	taskPtr->SetPriority(static_cast<imtdesk::ITask::TaskPriority>(record.value("Priority").toInt()));
	taskPtr->SetStartDate(imtdb::RecordDateTimeToString(record, "StartDate"));
	taskPtr->SetDueDate(imtdb::RecordDateTimeToString(record, "DueDate"));
	taskPtr->SetPlannedEffort(record.value("PlannedEffort").toInt());
	taskPtr->SetCreatedAt(imtdb::RecordDateTimeToString(record, "CreatedAt"));
	taskPtr->SetUpdatedAt(imtdb::RecordDateTimeToString(record, "UpdatedAt"));
	taskPtr->SetCompletedAt(imtdb::RecordDateTimeToString(record, "CompletedAt"));

	return taskPtr;
}


imtdb::IDatabaseObjectDelegate::NewObjectQuery CTaskDbDelegateComp::CreateNewObjectQuery(
			const QByteArray& typeId,
			const QByteArray& proposedObjectId,
			const QString& objectName,
			const QString& /*objectDescription*/,
			const istd::IChangeable* valuePtr,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	if (typeId != "Task"){
		return NewObjectQuery();
	}

	const imtdesk::ITask* taskPtr = dynamic_cast<const imtdesk::ITask*>(valuePtr);
	if (taskPtr == nullptr){
		return NewObjectQuery();
	}

	QByteArray taskId = proposedObjectId;
	if (taskId.isEmpty()){
		taskId = QUuid::createUuid().toString(QUuid::WithoutBraces).toUtf8();
	}

	QString taskIdSql;
	if (!IdToSql(taskId, taskIdSql)){
		SendErrorMessage(0, QStringLiteral("Task id '%1' is not valid").arg(QString::fromUtf8(taskId)));
		return NewObjectQuery();
	}

	QString title = taskPtr->GetTitle();
	if (title.isEmpty()){
		title = objectName;
	}

	const QString valuesQuery = CreateTaskValuesQuery(*taskPtr, taskIdSql);
	if (valuesQuery.isEmpty()){
		return NewObjectQuery();
	}

	const QString nowUtc = imtdb::UtcNow();

	// PostgreSQL numbers the rows itself (SERIAL); SQLite gets the next number here.
	QString insertQuery;
	if (IsSqliteDriver()){
		insertQuery = QStringLiteral(
					R"(INSERT INTO "Tasks" ("Id", "Number", "Title", "CreatedAt", "UpdatedAt") )"
					R"(VALUES(%1, (SELECT COALESCE(MAX("Number"), 0) + 1 FROM "Tasks"), '%2', '%3', '%3');)")
					.arg(taskIdSql, imtdb::EscapeSql(title), nowUtc);
	}
	else{
		insertQuery = QStringLiteral(
					R"(INSERT INTO "Tasks" ("Id", "Title", "CreatedAt", "UpdatedAt") VALUES(%1, '%2', '%3', '%3');)")
					.arg(taskIdSql, imtdb::EscapeSql(title), nowUtc);
	}

	NewObjectQuery retVal;
	retVal.query = (insertQuery + QStringLiteral("\n") + valuesQuery).toUtf8();

	return retVal;
}


QByteArray CTaskDbDelegateComp::CreateUpdateObjectQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const QByteArray& objectId,
			const istd::IChangeable& object,
			const imtbase::IOperationContext* /*operationContextPtr*/,
			bool /*useExternDelegate*/) const
{
	const imtdesk::ITask* taskPtr = dynamic_cast<const imtdesk::ITask*>(&object);
	QString taskIdSql;
	if (taskPtr == nullptr || objectId.isEmpty() || !IdToSql(objectId, taskIdSql)){
		return QByteArray();
	}

	return CreateTaskValuesQuery(*taskPtr, taskIdSql).toUtf8();
}


QByteArray CTaskDbDelegateComp::CreateDeleteObjectsQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const QByteArrayList& objectIds,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	QStringList idsSql;
	for (const QByteArray& objectId : objectIds){
		QString idSql;
		if (objectId.isEmpty() || !IdToSql(objectId, idSql)){
			return QByteArray();
		}

		idsSql << idSql;
	}

	if (idsSql.isEmpty()){
		return QByteArray();
	}

	const QString idList = idsSql.join(QStringLiteral(", "));

	return QStringLiteral(
				"DELETE FROM \"TaskWatchers\" WHERE \"TaskId\" IN (%1);\n"
				"DELETE FROM \"Tasks\" WHERE \"Id\" IN (%1);")
				.arg(idList).toUtf8();
}


QByteArray CTaskDbDelegateComp::CreateRenameObjectQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const QByteArray& objectId,
			const QString& newObjectName,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	QString taskIdSql;
	if (objectId.isEmpty() || newObjectName.isEmpty() || !IdToSql(objectId, taskIdSql)){
		return QByteArray();
	}

	return QStringLiteral(R"(UPDATE "Tasks" SET "Title"='%1', "UpdatedAt"='%2' WHERE "Id"=%3;)")
				.arg(imtdb::EscapeSql(newObjectName), imtdb::UtcNow(), taskIdSql).toUtf8();
}


QByteArray CTaskDbDelegateComp::CreateDescriptionObjectQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const QByteArray& objectId,
			const QString& description,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	QString taskIdSql;
	if (objectId.isEmpty() || !IdToSql(objectId, taskIdSql)){
		return QByteArray();
	}

	return QStringLiteral(R"(UPDATE "Tasks" SET "Description"='%1', "UpdatedAt"='%2' WHERE "Id"=%3;)")
				.arg(imtdb::EscapeSql(description), imtdb::UtcNow(), taskIdSql).toUtf8();
}


bool CTaskDbDelegateComp::SetCollectionItemMetaInfoFromRecord(
			const QSqlRecord& record,
			idoc::IDocumentMetaInfo& metaInfo) const
{
	if (record.contains("Title")){
		metaInfo.SetMetaInfo(idoc::IDocumentMetaInfo::MIT_TITLE, record.value("Title"));
	}

	if (record.contains("Description")){
		metaInfo.SetMetaInfo(idoc::IDocumentMetaInfo::MIT_DESCRIPTION, record.value("Description"));
	}

	if (record.contains("UpdatedAt")){
		metaInfo.SetMetaInfo(idoc::IDocumentMetaInfo::MIT_MODIFICATION_TIME, record.value("UpdatedAt").toDateTime());
	}

	if (record.contains("CreatedAt")){
		metaInfo.SetMetaInfo(idoc::IDocumentMetaInfo::MIT_CREATION_TIME, record.value("CreatedAt").toDateTime());
	}

	return true;
}


// protected methods

// reimplemented (imtdb::CSqlDatabaseObjectDelegateCompBase)

QString CTaskDbDelegateComp::GetCreationTimeColumn() const
{
	return QStringLiteral("CreatedAt");
}


bool CTaskDbDelegateComp::CreateTableIfNeeded()
{
	if (!BaseClass::CreateTableIfNeeded()){
		return false;
	}

	// The tables created before the index
	if (m_databaseEngineCompPtr.IsValid() && TableExists(QStringLiteral("Tasks"))){
		QSqlError indexError;
		m_databaseEngineCompPtr->ExecSqlQuery(R"(CREATE INDEX IF NOT EXISTS "IX_Tasks_CreatorId" ON "Tasks" ("CreatorId");)", &indexError);
		if (indexError.type() != QSqlError::NoError){
			SendErrorMessage(0, QStringLiteral("Tasks index could not be created: %1").arg(indexError.text()));
		}
	}

	return true;
}


bool CTaskDbDelegateComp::CreateCustomFilterConditions(const iprm::IParamsSet& filterParams, QStringList& conditions) const
{
	if (imtbase::HasParameterOfAnotherType<imtauth::IUserGroupFilter>(filterParams, QByteArrayLiteral("GroupFilter"))){
		return false;
	}

	iprm::TParamsPtr<imtauth::IUserGroupFilter> groupFilterParamPtr(&filterParams, "GroupFilter", false);
	if (groupFilterParamPtr.IsValid()){
		// A filter that cannot be built selects nothing: visibility fails closed.
		const QString visibilityCondition = CreateVisibilityCondition(groupFilterParamPtr->GetUserId());
		conditions << (visibilityCondition.isEmpty() ? QStringLiteral("1=0") : visibilityCondition);
	}

	return true;
}


// private methods

bool CTaskDbDelegateComp::IdToSql(const QByteArray& id, QString& sqlValue) const
{
	if (id.isEmpty()){
		sqlValue = QStringLiteral("NULL");

		return true;
	}

	if (!IsSqliteDriver()){
		const QUuid uuid = QUuid::fromString(QString::fromUtf8(id));
		if (uuid.isNull()){
			return false;
		}

		sqlValue = QStringLiteral("'%1'").arg(uuid.toString(QUuid::WithoutBraces));

		return true;
	}

	sqlValue = QStringLiteral("'%1'").arg(imtdb::EscapeSql(QString::fromUtf8(id)));

	return true;
}


QString CTaskDbDelegateComp::CreateTaskValuesQuery(const imtdesk::ITask& task, const QString& taskIdSql) const
{
	QString ticketIdSql;
	QString assigneeIdSql;
	QString creatorIdSql;
	if (!IdToSql(task.GetTicketId(), ticketIdSql)
				|| !IdToSql(task.GetAssigneeId(), assigneeIdSql)
				|| !IdToSql(task.GetCreatorId(), creatorIdSql)){
		SendErrorMessage(0, QStringLiteral("Task %1 refers to a ticket or user with an invalid id").arg(taskIdSql));

		return QString();
	}

	QStringList watcherIdsSql;
	for (const QByteArray& watcherId : task.GetWatcherIds()){
		QString watcherIdSql;
		if (watcherId.isEmpty() || !IdToSql(watcherId, watcherIdSql)){
			SendErrorMessage(0, QStringLiteral("Task %1 has a watcher with an invalid id").arg(taskIdSql));

			return QString();
		}

		watcherIdsSql << watcherIdSql;
	}

	QStringList assignments;
	assignments << QStringLiteral(R"("Title"='%1')").arg(imtdb::EscapeSql(task.GetTitle()));
	assignments << QStringLiteral(R"("Description"='%1')").arg(imtdb::EscapeSql(task.GetDescription()));
	assignments << QStringLiteral(R"("TicketId"=%1)").arg(ticketIdSql);
	assignments << QStringLiteral(R"("ProjectId"=%1)").arg(imtdb::SqlLiteralOrNull(QString::fromUtf8(task.GetProjectId())));
	assignments << QStringLiteral(R"("AssigneeId"=%1)").arg(assigneeIdSql);
	assignments << QStringLiteral(R"("CreatorId"=%1)").arg(creatorIdSql);
	assignments << QStringLiteral(R"("Status"=%1)").arg(int(task.GetStatus()));
	assignments << QStringLiteral(R"("Priority"=%1)").arg(int(task.GetPriority()));
	assignments << QStringLiteral(R"("StartDate"=%1)").arg(DateToSqlOrNull(task.GetStartDate()));
	assignments << QStringLiteral(R"("DueDate"=%1)").arg(DateToSqlOrNull(task.GetDueDate()));
	assignments << QStringLiteral(R"("PlannedEffort"=%1)").arg(qMax(0, task.GetPlannedEffort()));
	assignments << QStringLiteral(R"("CompletedAt"=%1)").arg(DateToSqlOrNull(task.GetCompletedAt()));
	assignments << QStringLiteral(R"("UpdatedAt"='%1')").arg(imtdb::UtcNow());

	QString query = QStringLiteral(R"(UPDATE "Tasks" SET %1 WHERE "Id"=%2;)")
				.arg(assignments.join(QStringLiteral(", ")), taskIdSql);

	query += QStringLiteral("\n") + QStringLiteral(R"(DELETE FROM "TaskWatchers" WHERE "TaskId"=%1;)").arg(taskIdSql);
	for (const QString& watcherIdSql : std::as_const(watcherIdsSql)){
		query += QStringLiteral("\n") + QStringLiteral(R"(INSERT INTO "TaskWatchers" ("TaskId", "UserId") VALUES(%1, %2);)")
					.arg(taskIdSql, watcherIdSql);
	}

	return query;
}


QString CTaskDbDelegateComp::CreateVisibilityCondition(const QByteArray& userId) const
{
	QString userIdSql;
	if (userId.isEmpty() || !IdToSql(userId, userIdSql)){
		return QString();
	}

	// A UNION, not an OR: every part is selected by its own index
	return QStringLiteral(
				R"("Id" IN (SELECT "Id" FROM "Tasks" WHERE "AssigneeId"=%1 UNION SELECT "Id" FROM "Tasks" WHERE "CreatorId"=%1 )"
				R"(UNION SELECT "TaskId" FROM "TaskWatchers" WHERE "UserId"=%1))")
				.arg(userIdSql);
}


} // namespace imtdeskdb


