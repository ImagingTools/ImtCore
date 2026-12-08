// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdeskdb/CSupportTicketDbDelegateComp.h>

// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QUuid>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlRecord>

// ACF includes
#include <imtdesk/ISupportTicket.h>
#include <imtdb/CDatabaseEngineComp.h>
#include <imtdb/imtdb.h>
#include <iprm/TParamsPtr.h>
#include <iprm/IIdParam.h>
#include <imtauth/IUserGroupFilter.h>
#include <imtauth/IUserInfo.h>
#include <imtgql/CGqlRequestContextManager.h>
#include <imtgql/IGqlContext.h>


namespace imtdeskdb
{


namespace
{


QString RecordValueToIsoString(const QVariant& value)
{
	const QDateTime dateTime = value.toDateTime();

	return dateTime.isValid() ? dateTime.toString(Qt::ISODateWithMs) : value.toString();
}


QString TextToSqlOrNull(const QString& value)
{
	return value.isEmpty() ? QStringLiteral("NULL") : QStringLiteral("'%1'").arg(imtdb::EscapeSql(value));
}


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


QString CSupportTicketDbDelegateComp::CreateExtendedFieldsUpdateQuery(
		const imtdesk::ISupportTicket& ticket,
		const QString& ticketId) const
{
	QStringList assignments;
	assignments << QStringLiteral(R"("WorkflowStatus"=%1)").arg(int(ticket.GetWorkflowStatus()));
	assignments << QStringLiteral(R"("StartDate"=%1)").arg(DateToSqlOrNull(ticket.GetStartDate()));
	assignments << QStringLiteral(R"("DueDate"=%1)").arg(DateToSqlOrNull(ticket.GetDueDate()));
	assignments << QStringLiteral(R"("PlannedEffort"=%1)").arg(qMax(0, ticket.GetPlannedEffort()));
	assignments << QStringLiteral(R"("SourceKind"=%1)").arg(int(ticket.GetSourceKind()));
	assignments << QStringLiteral(R"("ConnectorId"=%1)").arg(TextToSqlOrNull(QString::fromUtf8(ticket.GetConnectorId())));
	assignments << QStringLiteral(R"("ProjectId"=%1)").arg(TextToSqlOrNull(QString::fromUtf8(ticket.GetProjectId())));
	assignments << QStringLiteral(R"("InstalledProductId"=%1)").arg(TextToSqlOrNull(QString::fromUtf8(ticket.GetInstalledProductId())));

	return QStringLiteral(R"(UPDATE "Tickets" SET %1 WHERE "Id"='%2';)")
			.arg(assignments.join(QStringLiteral(", ")), imtdb::EscapeSql(ticketId));
}


void CSupportTicketDbDelegateComp::EnsureExtendedColumns() const
{
	if (!TableExists("Tickets")){
		return;
	}

	const bool isSqlite = IsSqliteDatabase();
	const QString timestampType = isSqlite ? QStringLiteral("TEXT") : QStringLiteral("TIMESTAMP WITHOUT TIME ZONE");

	const QList<QPair<QString, QString>> columns = {
		{QStringLiteral("WorkflowStatus"), QStringLiteral("INTEGER NOT NULL DEFAULT 0")},
		{QStringLiteral("StartDate"), timestampType},
		{QStringLiteral("DueDate"), timestampType},
		{QStringLiteral("PlannedEffort"), QStringLiteral("INTEGER NOT NULL DEFAULT 0")},
		{QStringLiteral("SourceKind"), QStringLiteral("INTEGER NOT NULL DEFAULT 0")},
		{QStringLiteral("ConnectorId"), QStringLiteral("TEXT")},
		{QStringLiteral("ProjectId"), QStringLiteral("TEXT")},
		{QStringLiteral("InstalledProductId"), QStringLiteral("TEXT")}
	};

	bool workflowStatusAdded = false;
	for (const QPair<QString, QString>& column : columns){
		const QString checkQuery = isSqlite
				? QStringLiteral("SELECT COUNT(*) > 0 FROM pragma_table_info('Tickets') WHERE name = '%1';").arg(column.first)
				: QStringLiteral("SELECT EXISTS (SELECT 1 FROM information_schema.columns WHERE table_name = 'Tickets' AND column_name = '%1');").arg(column.first);

		QSqlError checkError;
		QSqlQuery checkResult = m_databaseEngineCompPtr->ExecSqlQuery(checkQuery.toUtf8(), &checkError);
		if (checkError.type() != QSqlError::NoError || !checkResult.next() || checkResult.value(0).toBool()){
			continue;
		}

		const QString alterQuery = QStringLiteral(R"(ALTER TABLE "Tickets" ADD COLUMN "%1" %2;)").arg(column.first, column.second);
		QSqlError alterError;
		m_databaseEngineCompPtr->ExecSqlQuery(alterQuery.toUtf8(), &alterError);
		if (alterError.type() != QSqlError::NoError){
			SendErrorMessage(0, QStringLiteral("Tickets.%1 column could not be added: %2").arg(column.first, alterError.text()));
		}
		else if (column.first == QLatin1String("WorkflowStatus")){
			workflowStatusAdded = true;
		}
	}

	if (workflowStatusAdded){
		// Derive workflow state of pre-existing tickets from the legacy Open/Closed status.
		const QByteArray backfillQuery = QStringLiteral(
				"UPDATE \"Tickets\" SET \"WorkflowStatus\" = CASE "
				"WHEN \"Status\" = %1 AND \"StateReason\" = %2 THEN %3 "
				"WHEN \"Status\" = %1 THEN %4 "
				"WHEN \"AssigneeIds\" <> '' THEN %5 "
				"ELSE %6 END;")
				.arg(int(imtdesk::ISupportTicket::TS_CLOSED))
				.arg(int(imtdesk::ISupportTicket::SR_NOT_PLANNED))
				.arg(int(imtdesk::ISupportTicket::WS_REJECTED))
				.arg(int(imtdesk::ISupportTicket::WS_CLOSED))
				.arg(int(imtdesk::ISupportTicket::WS_ASSIGNED))
				.arg(int(imtdesk::ISupportTicket::WS_NEW))
				.toUtf8();
		QSqlError backfillError;
		m_databaseEngineCompPtr->ExecSqlQuery(backfillQuery, &backfillError);
		if (backfillError.type() != QSqlError::NoError){
			SendErrorMessage(0, QStringLiteral("Tickets.WorkflowStatus backfill failed: %1").arg(backfillError.text()));
		}
	}

	const QByteArrayList indexQueries = {
		QByteArrayLiteral(R"(CREATE INDEX IF NOT EXISTS "IX_Tickets_DueDate" ON "Tickets" ("DueDate");)"),
		QByteArrayLiteral(R"(CREATE INDEX IF NOT EXISTS "IX_Tickets_WorkflowStatus" ON "Tickets" ("WorkflowStatus");)"),
		QByteArrayLiteral(R"(CREATE INDEX IF NOT EXISTS "IX_Tickets_ProjectId" ON "Tickets" ("ProjectId");)"),
		QByteArrayLiteral(R"(CREATE INDEX IF NOT EXISTS "IX_Tickets_InstalledProductId" ON "Tickets" ("InstalledProductId");)")
	};
	for (const QByteArray& indexQuery : indexQueries){
		QSqlError indexError;
		m_databaseEngineCompPtr->ExecSqlQuery(indexQuery, &indexError);
		if (indexError.type() != QSqlError::NoError){
			SendErrorMessage(0, QStringLiteral("Tickets index could not be created: %1").arg(indexError.text()));
		}
	}
}


// User text is appended, not passed to QString::arg(): a following arg() would replace a "%N" typed in it
static QString QuoteText(const QString& text)
{
	return QLatin1Char('\'') + imtdb::EscapeSql(text) + QLatin1Char('\'');
}


QString CSupportTicketDbDelegateComp::EscapeSqlLikePattern(const QString& value) const
{
	QString escaped = value;
	escaped.replace("\\", "\\\\");
	escaped.replace("%", "\\%");
	escaped.replace("_", "\\_");
	escaped.replace('\'', "''");
	return escaped;
}

bool CSupportTicketDbDelegateComp::IsSqliteDatabase() const
{
	return m_databaseEngineCompPtr.IsValid()
			&& m_databaseEngineCompPtr->GetDatabaseDriverId().compare(
				QByteArrayLiteral("QSQLITE"),
				Qt::CaseInsensitive) == 0;
}

QString CSupportTicketDbDelegateComp::CreateVisibilityCondition(
		const QByteArray& userId,
		const QByteArrayList& currentUserGroups) const
{
	if (userId.isEmpty()){
		return QString();
	}

	const QString escapedUserId = imtdb::EscapeSql(QString::fromUtf8(userId));
	const QString escapedUserIdForLike = EscapeSqlLikePattern(QString::fromUtf8(userId));
	const QString assigneeLikePattern = QStringLiteral("%%,%1,%%").arg(escapedUserIdForLike);
	QStringList escapedCurrentUserGroups;
	for (const QByteArray& groupId : currentUserGroups){
		const QString escapedGroupId = imtdb::EscapeSql(QString::fromUtf8(groupId));
		if (!escapedGroupId.isEmpty()){
			escapedCurrentUserGroups << QStringLiteral("'%1'").arg(escapedGroupId);
		}
	}

	QStringList visibilityConditions;
	visibilityConditions << QStringLiteral(R"("ReporterId"='%1')").arg(escapedUserId);
	visibilityConditions << QStringLiteral("(\"AssigneeIds\" IS NOT NULL AND (',' || \"AssigneeIds\" || ',') LIKE '%1' ESCAPE '\\')").arg(assigneeLikePattern);
	if (!escapedCurrentUserGroups.isEmpty()){
		if (IsSqliteDatabase()){
			const QString groupsInClause = escapedCurrentUserGroups.join(", ");
			visibilityConditions << QString(
				"(EXISTS (SELECT 1 FROM \"Users\" AS \"ReporterUser\" "
				"JOIN json_each(\"ReporterUser\".\"Document\", '$.Groups') AS \"ReporterGroup\" "
				"WHERE \"ReporterUser\".\"State\"='Active' "
				"AND \"ReporterUser\".\"DocumentId\" = \"ReporterId\" "
				"AND \"ReporterGroup\".\"value\" IN (%1)) "
				"OR EXISTS (SELECT 1 FROM \"Users\" AS \"AssigneeUser\" "
				"JOIN json_each(\"AssigneeUser\".\"Document\", '$.Groups') AS \"AssigneeGroup\" "
				"WHERE \"AssigneeUser\".\"State\"='Active' "
				"AND \"AssigneeIds\" IS NOT NULL "
				"AND (',' || \"AssigneeIds\" || ',') LIKE ('%%,' || \"AssigneeUser\".\"DocumentId\" || ',%%') "
				"AND \"AssigneeGroup\".\"value\" IN (%1)))").arg(groupsInClause);
		}
		else{
			const QString groupsArray = QStringLiteral("array[%1]").arg(escapedCurrentUserGroups.join(", "));
			visibilityConditions << QString(
				"(EXISTS (SELECT 1 FROM \"Users\" AS \"ReporterUser\" "
				"WHERE \"ReporterUser\".\"State\"='Active' "
				"AND \"ReporterUser\".\"DocumentId\" = \"ReporterId\" "
				"AND (\"ReporterUser\".\"Document\"->'Groups' ?| %1)) "
				"OR EXISTS (SELECT 1 FROM \"Users\" AS \"AssigneeUser\" "
				"WHERE \"AssigneeUser\".\"State\"='Active' "
				"AND \"AssigneeIds\" IS NOT NULL "
				"AND (',' || \"AssigneeIds\" || ',') LIKE ('%%,' || \"AssigneeUser\".\"DocumentId\"::text || ',%%') "
				"AND (\"AssigneeUser\".\"Document\"->'Groups' ?| %1)))").arg(groupsArray);
		}
	}

	return QStringLiteral("(%1)").arg(visibilityConditions.join(" OR "));
}


QByteArray CSupportTicketDbDelegateComp::GetSelectionQuery(
		const QByteArray& objectId,
		int offset,
		int count,
		const iprm::IParamsSet* paramsPtr) const
{
	QByteArray baseQuery = BaseClass::GetSelectionQuery(objectId, offset, count, paramsPtr);
	if (baseQuery.isEmpty()){
		return baseQuery;
	}

	// The server of a product sees the tickets that came through it
	iprm::TParamsPtr<iprm::IIdParam> connectorFilterParamPtr(paramsPtr, "ConnectorFilter", false);
	if (connectorFilterParamPtr.IsValid()){
		const QString connectorId = QString::fromUtf8(connectorFilterParamPtr->GetId());
		if (connectorId.isEmpty()){
			return QStringLiteral(R"(SELECT * FROM (%1) AS "FilteredTickets" WHERE 1=0)")
					.arg(QString::fromUtf8(baseQuery)).toUtf8();
		}

		return QStringLiteral(R"(SELECT * FROM (%1) AS "FilteredTickets" WHERE "ConnectorId"='%2')")
				.arg(QString::fromUtf8(baseQuery), imtdb::EscapeSql(connectorId)).toUtf8();
	}

	iprm::TParamsPtr<imtauth::IUserGroupFilter> groupFilterParamPtr(paramsPtr, "GroupFilter", false);
	if (!groupFilterParamPtr.IsValid()){
		return baseQuery;
	}

	const QString visibilityCondition = CreateVisibilityCondition(
				groupFilterParamPtr->GetUserId(),
				groupFilterParamPtr->GetGroupIds());
	if (visibilityCondition.isEmpty()){
		return QStringLiteral(R"(SELECT * FROM (%1) AS "FilteredTickets" WHERE 1=0)")
				.arg(baseQuery).toUtf8();
	}

	const QString baseQueryStr = QString::fromUtf8(baseQuery);
	return QStringLiteral(R"(SELECT * FROM (%1) AS "FilteredTickets" WHERE %2)")
			.arg(baseQueryStr, visibilityCondition).toUtf8();
}


istd::IChangeableUniquePtr CSupportTicketDbDelegateComp::CreateObjectFromRecord(
		const QSqlRecord& record,
		const iprm::IParamsSet* /*dataConfigurationPtr*/) const
{
	if (!m_databaseEngineCompPtr.IsValid() || !m_ticketFactCompPtr.IsValid()){
		return nullptr;
	}

	istd::TUniqueInterfacePtr<imtdesk::ISupportTicket> ticketPtr = m_ticketFactCompPtr.CreateInstance();
	if (!ticketPtr.IsValid()){
		return nullptr;
	}

	if (record.contains("Id")){
		ticketPtr->SetId(imtdb::VariantToByteArray(record.value("Id")));
	}
	if (record.contains("Title")){
		ticketPtr->SetTitle(record.value("Title").toString());
	}
	if (record.contains("Description")){
		ticketPtr->SetDescription(record.value("Description").toString());
	}
	if (record.contains("TicketType")){
		ticketPtr->SetTicketType(static_cast<imtdesk::ISupportTicket::TicketType>(record.value("TicketType").toInt()));
	}
	if (record.contains("Status")){
		ticketPtr->SetStatus(static_cast<imtdesk::ISupportTicket::TicketStatus>(record.value("Status").toInt()));
	}
	if (record.contains("StateReason")){
		ticketPtr->SetStateReason(static_cast<imtdesk::ISupportTicket::StateReason>(record.value("StateReason").toInt()));
	}
	if (record.contains("Priority")){
		ticketPtr->SetPriority(static_cast<imtdesk::ISupportTicket::TicketPriority>(record.value("Priority").toInt()));
	}
	if (record.contains("AssigneeIds")){
		const QString assigneesStr = record.value("AssigneeIds").toString();
		QByteArrayList assigneeIds;
		if (!assigneesStr.isEmpty()){
			for (const QString& s : assigneesStr.split(',')){
				assigneeIds.append(s.trimmed().toUtf8());
			}
		}
		ticketPtr->SetAssigneeIds(assigneeIds);
	}
	if (record.contains("ReporterId")){
		ticketPtr->SetReporterId(imtdb::VariantToByteArray(record.value("ReporterId")));
	}
	if (record.contains("ConversationId")){
		ticketPtr->SetConversationId(imtdb::VariantToByteArray(record.value("ConversationId")));
	}
	if (record.contains("MessageId")){
		ticketPtr->SetMessageId(imtdb::VariantToByteArray(record.value("MessageId")));
	}
	if (record.contains("Locked")){
		ticketPtr->SetLocked(record.value("Locked").toBool());
	}
	if (record.contains("LockReason")){
		ticketPtr->SetLockReason(record.value("LockReason").toString());
	}
	if (record.contains("Number")){
		ticketPtr->SetNumber(record.value("Number").toInt());
	}
	if (record.contains("CreatedAt")){
		QVariant val = record.value("CreatedAt");
		QDateTime dt = val.toDateTime();
		ticketPtr->SetCreatedAt(dt.isValid() ? dt.toString(Qt::ISODateWithMs) : val.toString());
	}
	if (record.contains("UpdatedAt")){
		QVariant val = record.value("UpdatedAt");
		QDateTime dt = val.toDateTime();
		ticketPtr->SetUpdatedAt(dt.isValid() ? dt.toString(Qt::ISODateWithMs) : val.toString());
	}
	if (record.contains("ClosedAt")){
		QVariant val = record.value("ClosedAt");
		QDateTime dt = val.toDateTime();
		ticketPtr->SetClosedAt(dt.isValid() ? dt.toString(Qt::ISODateWithMs) : val.toString());
	}
	if (record.contains("ResolvedAt")){
		QVariant val = record.value("ResolvedAt");
		QDateTime dt = val.toDateTime();
		ticketPtr->SetResolvedAt(dt.isValid() ? dt.toString(Qt::ISODateWithMs) : val.toString());
	}
	if (record.contains("WorkflowStatus")){
		ticketPtr->SetWorkflowStatus(static_cast<imtdesk::ISupportTicket::WorkflowStatus>(record.value("WorkflowStatus").toInt()));
	}
	if (record.contains("StartDate")){
		ticketPtr->SetStartDate(RecordValueToIsoString(record.value("StartDate")));
	}
	if (record.contains("DueDate")){
		ticketPtr->SetDueDate(RecordValueToIsoString(record.value("DueDate")));
	}
	if (record.contains("PlannedEffort")){
		ticketPtr->SetPlannedEffort(record.value("PlannedEffort").toInt());
	}
	if (record.contains("SourceKind")){
		ticketPtr->SetSourceKind(static_cast<imtdesk::ISupportTicket::SourceKind>(record.value("SourceKind").toInt()));
	}
	if (record.contains("ConnectorId")){
		ticketPtr->SetConnectorId(record.value("ConnectorId").toString().toUtf8());
	}
	if (record.contains("ProjectId")){
		ticketPtr->SetProjectId(record.value("ProjectId").toString().toUtf8());
	}
	if (record.contains("InstalledProductId")){
		ticketPtr->SetInstalledProductId(record.value("InstalledProductId").toString().toUtf8());
	}
	// EntityReferences are loaded from the TicketEntityReferences junction table
	if (m_databaseEngineCompPtr.IsValid() && record.contains("Id")){
		QByteArray ticketId = imtdb::VariantToByteArray(record.value("Id"));
		if (!ticketId.isEmpty()){
			QString escaped = QString::fromUtf8(ticketId);
			escaped.replace('\'', "''");
			QByteArray refQuery = QString(
				"SELECT ter.\"EntityReferenceId\" "
				"FROM \"TicketEntityReferences\" ter "
				"WHERE ter.\"TicketId\"='%1' ORDER BY ter.\"CreatedAt\" ASC;")
				.arg(escaped).toUtf8();

			QSqlError sqlError;
			QSqlQuery sqlQuery = m_databaseEngineCompPtr->ExecSqlQuery(refQuery, &sqlError);
			if (sqlError.type() == QSqlError::NoError){
				QByteArrayList refIds;
				while (sqlQuery.next()){
					refIds << imtdb::VariantToByteArray(sqlQuery.record().value("EntityReferenceId"));
				}
				if (!refIds.isEmpty()){
					ticketPtr->SetEntityReferences(refIds);
				}
			}
		}
	}

	return ticketPtr;
}


imtdb::IDatabaseObjectDelegate::NewObjectQuery CSupportTicketDbDelegateComp::CreateNewObjectQuery(
		const QByteArray& typeId,
		const QByteArray& proposedObjectId,
		const QString& objectName,
		const QString& /*objectDescription*/,
		const istd::IChangeable* valuePtr,
		const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	if (typeId.isEmpty() || typeId != "Ticket"){
		return NewObjectQuery();
	}

	const imtdesk::ISupportTicket* ticketPtr = dynamic_cast<const imtdesk::ISupportTicket*>(valuePtr);
	if (ticketPtr == nullptr){
		return NewObjectQuery();
	}

	QByteArray ticketId = proposedObjectId;
	if (ticketId.isEmpty()){
		ticketId = QUuid::createUuid().toString(QUuid::WithoutBraces).toUtf8();
	}

	QString title = ticketPtr->GetTitle();
	if (title.isEmpty()){
		title = objectName;
	}

	// Build assigneeIds as comma-separated string
	QStringList assigneeStrs;
	for (const QByteArray& aid : ticketPtr->GetAssigneeIds()){
		assigneeStrs.append(QString::fromUtf8(aid));
	}
	const QString assigneeIdsStr = assigneeStrs.join(',');

	QString reporterId = QString::fromUtf8(ticketPtr->GetReporterId());
	if (reporterId.isEmpty()){
		// Ticket saved without a preceding update: its creator is the reporter.
		const imtgql::IGqlContext* gqlContextPtr = imtgql::CGqlRequestContextManager::GetContext();
		if (gqlContextPtr != nullptr){
			reporterId = QString::fromUtf8(gqlContextPtr->GetUserId());
		}
	}
	const QString reporterSql = reporterId.isEmpty() ? QStringLiteral("NULL") : QuoteText(reporterId);
	const QString conversationId = QString::fromUtf8(ticketPtr->GetConversationId());
	const QString messageId = QString::fromUtf8(ticketPtr->GetMessageId());
	const QString resolvedAt = ticketPtr->GetResolvedAt();
	const QString closedAt = ticketPtr->GetClosedAt();

	const QString assigneesSql = assigneeIdsStr.isEmpty() ? "''" : QStringLiteral("'%1'").arg(assigneeIdsStr);
	const QString convSql = conversationId.isEmpty() ? "NULL" : QStringLiteral("'%1'").arg(conversationId);
	const QString msgSql = messageId.isEmpty() ? "NULL" : QStringLiteral("'%1'").arg(messageId);
	const QString resolvedSql = resolvedAt.isEmpty() ? "NULL" : QStringLiteral("'%1'").arg(resolvedAt);
	const QString closedSql = closedAt.isEmpty() ? "NULL" : QStringLiteral("'%1'").arg(closedAt);

	const QString lockReasonSql = ticketPtr->GetLockReason().isEmpty() ? QStringLiteral("NULL") : QuoteText(ticketPtr->GetLockReason());

	const QString nowUtc = imtdb::UtcNow();

	QString combinedQuery;

	// INSERT into Tickets table (without EntityReferences column — now in junction table)
	combinedQuery += QString(
		"INSERT INTO \"Tickets\" "
		"(\"Id\", \"Title\", \"Description\", \"TicketType\", \"Status\", \"StateReason\", \"Priority\", "
		"\"AssigneeIds\", \"ReporterId\", \"ConversationId\", \"MessageId\", "
		"\"Locked\", \"LockReason\", "
		"\"ResolvedAt\", \"ClosedAt\", \"CreatedAt\", \"UpdatedAt\") "
		"VALUES('%1', ").arg(ticketId)
		+ QuoteText(title) + QStringLiteral(", ")
		+ QuoteText(ticketPtr->GetDescription()) + QStringLiteral(", ")
		+ QString("%1, %2, %3, %4, %5, ")
			.arg(ticketPtr->GetTicketType())
			.arg(ticketPtr->GetStatus())
			.arg(ticketPtr->GetStateReason())
			.arg(ticketPtr->GetPriority())
			.arg(assigneesSql)
		+ reporterSql
		+ QString(", %1, %2, %3, ")
			.arg(convSql)
			.arg(msgSql)
			.arg(ticketPtr->IsLocked() ? "TRUE" : "FALSE")
		+ lockReasonSql
		+ QString(", %1, %2, '%3', '%4');")
			.arg(resolvedSql)
			.arg(closedSql)
			.arg(nowUtc)
			.arg(nowUtc);

	combinedQuery += QStringLiteral("\n") + CreateExtendedFieldsUpdateQuery(*ticketPtr, QString::fromUtf8(ticketId));

	// INSERT into TicketEntityReferences junction table using entity reference IDs
	const QByteArrayList entityRefIds = ticketPtr->GetEntityReferences();
	for (const QByteArray& refId : entityRefIds){
		QString escapedRefId = QString::fromUtf8(refId);
		escapedRefId.replace('\'', "''");
		combinedQuery += QString(
			"\nINSERT INTO \"TicketEntityReferences\" "
			"(\"TicketId\", \"EntityReferenceId\", \"CreatedAt\") "
			"VALUES('%1', '%2', '%3');")
			.arg(ticketId)
			.arg(escapedRefId)
			.arg(nowUtc);
	}

	NewObjectQuery retVal;
	retVal.query = combinedQuery.toUtf8();

	return retVal;
}


QByteArray CSupportTicketDbDelegateComp::CreateUpdateObjectQuery(
		const imtbase::IObjectCollection& /*collection*/,
		const QByteArray& objectId,
		const istd::IChangeable& object,
		const imtbase::IOperationContext* /*operationContextPtr*/,
		bool /*useExternDelegate*/) const
{
	const imtdesk::ISupportTicket* ticketPtr = dynamic_cast<const imtdesk::ISupportTicket*>(&object);
	if (ticketPtr == nullptr){
		return QByteArray();
	}

	// Build assigneeIds as comma-separated string
	QStringList assigneeStrs;
	for (const QByteArray& aid : ticketPtr->GetAssigneeIds()){
		assigneeStrs.append(QString::fromUtf8(aid));
	}
	const QString assigneeIdsStr = assigneeStrs.join(',');

	const QString conversationId = QString::fromUtf8(ticketPtr->GetConversationId());
	const QString messageId = QString::fromUtf8(ticketPtr->GetMessageId());
	const QString resolvedAt = ticketPtr->GetResolvedAt();
	const QString closedAt = ticketPtr->GetClosedAt();
	const QString assigneesSql = assigneeIdsStr.isEmpty() ? "''" : QStringLiteral("'%1'").arg(assigneeIdsStr);
	const QString convSql = conversationId.isEmpty() ? "NULL" : QStringLiteral("'%1'").arg(conversationId);
	const QString msgSql = messageId.isEmpty() ? "NULL" : QStringLiteral("'%1'").arg(messageId);
	const QString resolvedSql = resolvedAt.isEmpty() ? "NULL" : QStringLiteral("'%1'").arg(resolvedAt);
	const QString closedSql = closedAt.isEmpty() ? "NULL" : QStringLiteral("'%1'").arg(closedAt);

	const QString lockReasonSql = ticketPtr->GetLockReason().isEmpty() ? QStringLiteral("NULL") : QuoteText(ticketPtr->GetLockReason());

	const QString nowUtc = imtdb::UtcNow();

	QString combinedQuery;

	combinedQuery += QStringLiteral("UPDATE \"Tickets\" SET \"Title\"=") + QuoteText(ticketPtr->GetTitle())
		+ QStringLiteral(", \"Description\"=") + QuoteText(ticketPtr->GetDescription())
		+ QString(
			", \"TicketType\"=%1, "
			"\"Status\"=%2, "
			"\"StateReason\"=%3, "
			"\"Priority\"=%4, "
			"\"AssigneeIds\"=%5, "
			"\"ConversationId\"=%6, "
			"\"MessageId\"=%7, "
			"\"Locked\"=%8, "
			"\"LockReason\"=")
			.arg(ticketPtr->GetTicketType())
			.arg(ticketPtr->GetStatus())
			.arg(ticketPtr->GetStateReason())
			.arg(ticketPtr->GetPriority())
			.arg(assigneesSql)
			.arg(convSql)
			.arg(msgSql)
			.arg(ticketPtr->IsLocked() ? "TRUE" : "FALSE")
		+ lockReasonSql
		+ QString(
			", \"ResolvedAt\"=%1, "
			"\"ClosedAt\"=%2, "
			"\"UpdatedAt\"='%3' "
			"WHERE \"Id\"='%4';")
			.arg(resolvedSql)
			.arg(closedSql)
			.arg(nowUtc)
			.arg(QString::fromUtf8(objectId));

	combinedQuery += QStringLiteral("\n") + CreateExtendedFieldsUpdateQuery(*ticketPtr, QString::fromUtf8(objectId));

	// Delete old junction rows and re-insert entity references using IDs
	combinedQuery += QString(
		"\nDELETE FROM \"TicketEntityReferences\" WHERE \"TicketId\"='%1';")
		.arg(objectId);

	const QByteArrayList entityRefIds = ticketPtr->GetEntityReferences();
	for (const QByteArray& refId : entityRefIds){
		QString escapedRefId = QString::fromUtf8(refId);
		escapedRefId.replace('\'', "''");
		combinedQuery += QString(
			"\nINSERT INTO \"TicketEntityReferences\" "
			"(\"TicketId\", \"EntityReferenceId\", \"CreatedAt\") "
			"VALUES('%1', '%2', '%3');")
			.arg(objectId)
			.arg(escapedRefId)
			.arg(nowUtc);
	}

	return combinedQuery.toUtf8();
}


QByteArray CSupportTicketDbDelegateComp::CreateDeleteObjectsQuery(
		const imtbase::IObjectCollection& /*collection*/,
		const QByteArrayList& objectIds,
		const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	if (objectIds.isEmpty()){
		return QByteArray();
	}

	QString idsStr;
	for (int i = 0; i < objectIds.size(); ++i){
		if (i > 0) idsStr += ", ";
		idsStr += QStringLiteral("'%1'").arg(objectIds[i]);
	}

	// Delete junction records first, then the tickets
	return QStringLiteral("DELETE FROM \"TicketEntityReferences\" WHERE \"TicketId\" IN (%1);\n"
		"DELETE FROM \"Tickets\" WHERE \"Id\" IN (%1);")
		.arg(idsStr)
		.toUtf8();
}


QByteArray CSupportTicketDbDelegateComp::CreateDeleteObjectSetQuery(
		const imtbase::IObjectCollection& /*collection*/,
		const iprm::IParamsSet* /*paramsPtr*/,
		const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	return QByteArray();
}


QByteArray CSupportTicketDbDelegateComp::CreateRenameObjectQuery(
		const imtbase::IObjectCollection& /*collection*/,
		const QByteArray& objectId,
		const QString& newObjectName,
		const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	if (objectId.isEmpty() || newObjectName.isEmpty()){
		return QByteArray();
	}

	return (QStringLiteral(R"(UPDATE "Tickets" SET "Title"=)") + QuoteText(newObjectName)
		+ QStringLiteral(R"(, "UpdatedAt"='%1' WHERE "Id"='%2';)").arg(imtdb::UtcNow(), QString::fromUtf8(objectId)))
		.toUtf8();
}


QByteArray CSupportTicketDbDelegateComp::CreateDescriptionObjectQuery(
		const imtbase::IObjectCollection& /*collection*/,
		const QByteArray& objectId,
		const QString& description,
		const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	if (objectId.isEmpty()){
		return QByteArray();
	}

	return (QStringLiteral(R"(UPDATE "Tickets" SET "Description"=)") + QuoteText(description)
		+ QStringLiteral(R"(, "UpdatedAt"='%1' WHERE "Id"='%2';)").arg(imtdb::UtcNow(), QString::fromUtf8(objectId)))
		.toUtf8();
}


bool CSupportTicketDbDelegateComp::SetCollectionItemMetaInfoFromRecord(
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
		QDateTime lastModificationTime = record.value("UpdatedAt").toDateTime();
		metaInfo.SetMetaInfo(idoc::IDocumentMetaInfo::MIT_MODIFICATION_TIME, lastModificationTime);
	}

	if (record.contains("CreatedAt")){
		QDateTime createdAtTime = record.value("CreatedAt").toDateTime();
		metaInfo.SetMetaInfo(idoc::IDocumentMetaInfo::MIT_CREATION_TIME, createdAtTime);
	}

	return true;
}


void CSupportTicketDbDelegateComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	if (!m_databaseEngineCompPtr.IsValid()){
		return;
	}

	// Create TicketEntityReferences junction table
	if (!TableExists("TicketEntityReferences")){
		QFile junctionScriptFile(imtdb::GetSqlResourcePath(*m_databaseEngineCompPtr, QStringLiteral("CreateTicketEntityReferencesTable.sql")));
		if (!junctionScriptFile.open(QFile::ReadOnly)){
			SendErrorMessage(0, QStringLiteral("TicketEntityReferences table creation script '%1' could not be loaded").arg(junctionScriptFile.fileName()));
			return;
		}

		QByteArray junctionQuery = junctionScriptFile.readAll();
		junctionScriptFile.close();
		junctionQuery.replace("${TableScheme}", "public");

		QSqlError junctionError;
		m_databaseEngineCompPtr->ExecSqlQuery(junctionQuery, &junctionError);

		if (junctionError.type() != QSqlError::NoError){
			qCritical() << __FILE__ << __LINE__
						<< "\n\t| TicketEntityReferences table could not be created"
						<< "\n\t| Error:" << junctionError
						<< "\n\t| Query:" << junctionQuery;
			SendErrorMessage(0, QStringLiteral("TicketEntityReferences table could not be created: %1").arg(junctionError.text()));
		}
	}

	// Normalize existing records: keep empty assignee list as empty string.
	{
		QSqlError migrationError;
		m_databaseEngineCompPtr->ExecSqlQuery(
			"UPDATE \"Tickets\" SET \"AssigneeIds\"='' WHERE \"AssigneeIds\" IS NULL;",
			&migrationError);
		if (migrationError.type() != QSqlError::NoError){
			qWarning() << "Tickets.AssigneeIds normalization warning:" << migrationError.text();
		}
	}

	EnsureExtendedColumns();
}


QString CSupportTicketDbDelegateComp::GetCreationTimeColumn() const
{
	return QStringLiteral("CreatedAt");
}


idoc::MetaInfoPtr CSupportTicketDbDelegateComp::CreateObjectMetaInfo(const QByteArray& typeId) const
{
	return BaseClass::CreateObjectMetaInfo(typeId);
}


bool CSupportTicketDbDelegateComp::SetObjectMetaInfoFromRecord(
		const QSqlRecord& record,
		idoc::IDocumentMetaInfo& metaInfo) const
{
	if (!BaseClass::SetObjectMetaInfoFromRecord(record, metaInfo)){
		return false;
	}
	Q_UNUSED(record);
	Q_UNUSED(metaInfo);
	return true;
}


} // namespace imtdeskdb
