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
#include <imtbase/imtbase.h>
#include <imtgql/CGqlRequestContextManager.h>
#include <imtgql/IGqlContext.h>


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
	assignments << QStringLiteral(R"("ConnectorId"=%1)").arg(imtdb::SqlLiteralOrNull(QString::fromUtf8(ticket.GetConnectorId())));
	assignments << QStringLiteral(R"("ProjectId"=%1)").arg(imtdb::SqlLiteralOrNull(QString::fromUtf8(ticket.GetProjectId())));
	assignments << QStringLiteral(R"("InstalledProductId"=%1)").arg(imtdb::SqlLiteralOrNull(QString::fromUtf8(ticket.GetInstalledProductId())));

	return QStringLiteral(R"(UPDATE "Tickets" SET %1 WHERE "Id"='%2';)")
			.arg(assignments.join(QStringLiteral(", ")), imtdb::EscapeSql(ticketId));
}


void CSupportTicketDbDelegateComp::EnsureExtendedColumns() const
{
	if (!TableExists("Tickets")){
		return;
	}

	const bool isSqlite = IsSqliteDriver();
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
		QByteArrayLiteral(R"(CREATE INDEX IF NOT EXISTS "IX_Tickets_InstalledProductId" ON "Tickets" ("InstalledProductId");)"),
		QByteArrayLiteral(R"(CREATE INDEX IF NOT EXISTS "IX_Tickets_ReporterId" ON "Tickets" ("ReporterId");)")
	};
	for (const QByteArray& indexQuery : indexQueries){
		QSqlError indexError;
		m_databaseEngineCompPtr->ExecSqlQuery(indexQuery, &indexError);
		if (indexError.type() != QSqlError::NoError){
			SendErrorMessage(0, QStringLiteral("Tickets index could not be created: %1").arg(indexError.text()));
		}
	}
}


QStringList CSupportTicketDbDelegateComp::CreateAssigneeRows(const QString& ticketId, const QByteArrayList& assigneeIds)
{
	QStringList retVal;
	for (const QByteArray& assigneeId : imtbase::UniqueIds(assigneeIds)){
		const QString userId = QString::fromUtf8(assigneeId).trimmed();
		if (imtbase::isValidUuid(userId.toUtf8())){
			retVal << QLatin1Char('(') + imtdb::SqlLiteral(ticketId) + QStringLiteral(", ") + imtdb::SqlLiteral(userId) + QLatin1Char(')');
		}
	}

	return retVal;
}


QString CSupportTicketDbDelegateComp::CreateAssigneeInsert(const QStringList& rows)
{
	return rows.isEmpty()
				? QString()
				: QStringLiteral("INSERT INTO \"TicketAssignees\" (\"TicketId\", \"UserId\") VALUES ") + rows.join(QStringLiteral(", ")) + QLatin1Char(';');
}


QString CSupportTicketDbDelegateComp::CreateAssigneesQuery(const QString& ticketId, const QByteArrayList& assigneeIds)
{
	const QString insert = CreateAssigneeInsert(CreateAssigneeRows(ticketId, assigneeIds));

	return QStringLiteral("\nDELETE FROM \"TicketAssignees\" WHERE \"TicketId\"=") + imtdb::SqlLiteral(ticketId) + QLatin1Char(';')
				+ (insert.isEmpty() ? QString() : QLatin1Char('\n') + insert);
}


bool CSupportTicketDbDelegateComp::EnsureAssigneesTable()
{
	if (TableExists(QStringLiteral("TicketAssignees"))){
		return true;
	}

	if (!m_databaseEngineCompPtr->BeginTransaction()){
		return false;
	}

	bool isDone = ExecuteTableScript(QByteArrayLiteral("CreateTicketAssigneesTable.sql"), QStringLiteral("TicketAssignees"));
	if (isDone && TableExists(QStringLiteral("Tickets"))){
		QStringList rows;
		QSqlError readError;
		QSqlQuery tickets = m_databaseEngineCompPtr->ExecSqlQuery(R"(SELECT "Id", "AssigneeIds" FROM "Tickets" WHERE "AssigneeIds" <> '';)", &readError);
		isDone = readError.type() == QSqlError::NoError;
		while (isDone && tickets.next()){
			rows << CreateAssigneeRows(tickets.value(0).toString(), tickets.value(1).toString().toUtf8().split(','));
		}

		constexpr qsizetype s_portionSize = 500;
		for (qsizetype offset = 0; isDone && offset < rows.size(); offset += s_portionSize){
			QSqlError writeError;
			m_databaseEngineCompPtr->ExecSqlQuery(CreateAssigneeInsert(rows.mid(offset, s_portionSize)).toUtf8(), &writeError);
			isDone = writeError.type() == QSqlError::NoError;
		}
	}

	if (!isDone){
		m_databaseEngineCompPtr->CancelTransaction();
		SendErrorMessage(0, QStringLiteral("The table of the assignees of the tickets could not be created"));

		return false;
	}

	return m_databaseEngineCompPtr->FinishTransaction();
}


QString CSupportTicketDbDelegateComp::CreateVisibilityCondition(
		const QByteArray& userId,
		const QByteArrayList& currentUserGroups) const
{
	if (userId.isEmpty()){
		return QString();
	}

	const QString userIdSql = imtdb::SqlLiteral(QString::fromUtf8(userId));
	QStringList groupsSql;
	for (const QByteArray& groupId : currentUserGroups){
		if (!groupId.isEmpty()){
			groupsSql << imtdb::SqlLiteral(QString::fromUtf8(groupId));
		}
	}

	// A UNION, not an OR: every part is selected by its own index
	QString selection = QStringLiteral("SELECT \"Id\" FROM \"Tickets\" WHERE \"ReporterId\"=") + userIdSql
				+ QStringLiteral(" UNION SELECT \"TicketId\" FROM \"TicketAssignees\" WHERE \"UserId\"=") + userIdSql;
	if (!groupsSql.isEmpty()){
		const QString groupList = groupsSql.join(QStringLiteral(", "));
		const QString isColleague = QStringLiteral("colleague.\"State\"='Active' AND ")
					+ (IsSqliteDriver()
								? QStringLiteral("EXISTS (SELECT 1 FROM json_each(colleague.\"Document\", '$.Groups') memberGroup WHERE memberGroup.\"value\" IN (") + groupList + QStringLiteral("))")
								: QStringLiteral("(colleague.\"Document\"->'Groups' ?| array[") + groupList + QStringLiteral("])"));
		selection += QStringLiteral(" UNION SELECT ticket.\"Id\" FROM \"Tickets\" ticket JOIN \"Users\" colleague ON colleague.\"DocumentId\"=ticket.\"ReporterId\" WHERE ") + isColleague
					+ QStringLiteral(" UNION SELECT assignee.\"TicketId\" FROM \"TicketAssignees\" assignee JOIN \"Users\" colleague ON colleague.\"DocumentId\"=assignee.\"UserId\" WHERE ") + isColleague;
	}

	return QStringLiteral("\"Id\" IN (") + selection + QLatin1Char(')');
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
		ticketPtr->SetStartDate(imtdb::RecordDateTimeToString(record, "StartDate"));
	}
	if (record.contains("DueDate")){
		ticketPtr->SetDueDate(imtdb::RecordDateTimeToString(record, "DueDate"));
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
	const QString reporterSql = imtdb::SqlLiteralOrNull(reporterId);
	const QString conversationId = QString::fromUtf8(ticketPtr->GetConversationId());
	const QString messageId = QString::fromUtf8(ticketPtr->GetMessageId());
	const QString resolvedAt = ticketPtr->GetResolvedAt();
	const QString closedAt = ticketPtr->GetClosedAt();

	const QString assigneesSql = imtdb::SqlLiteral(assigneeIdsStr);
	const QString convSql = imtdb::SqlLiteralOrNull(conversationId);
	const QString msgSql = imtdb::SqlLiteralOrNull(messageId);
	const QString resolvedSql = imtdb::SqlLiteralOrNull(resolvedAt);
	const QString closedSql = imtdb::SqlLiteralOrNull(closedAt);

	const QString lockReasonSql = imtdb::SqlLiteralOrNull(ticketPtr->GetLockReason());

	const QString nowUtc = imtdb::UtcNow();

	QString combinedQuery;

	// INSERT into Tickets table (without EntityReferences column — now in junction table)
	// User text is appended, not passed to QString::arg(): a following arg() would replace a "%N" typed in it
	combinedQuery += QString(
		"INSERT INTO \"Tickets\" "
		"(\"Id\", \"Title\", \"Description\", \"TicketType\", \"Status\", \"StateReason\", \"Priority\", "
		"\"AssigneeIds\", \"ReporterId\", \"ConversationId\", \"MessageId\", "
		"\"Locked\", \"LockReason\", "
		"\"ResolvedAt\", \"ClosedAt\", \"CreatedAt\", \"UpdatedAt\") "
		"VALUES('%1', ").arg(imtdb::EscapeSql(QString::fromUtf8(ticketId)))
		+ imtdb::SqlLiteral(title) + QStringLiteral(", ")
		+ imtdb::SqlLiteral(ticketPtr->GetDescription()) + QStringLiteral(", ")
		+ QString("%1, %2, %3, %4, %5, ")
			.arg(ticketPtr->GetTicketType())
			.arg(ticketPtr->GetStatus())
			.arg(ticketPtr->GetStateReason())
			.arg(ticketPtr->GetPriority())
			.arg(assigneesSql)
		+ reporterSql
		+ QString(", %1, %2, %3, ")
			.arg(
						convSql,
						msgSql,
						ticketPtr->IsLocked() ? "TRUE" : "FALSE")
		+ lockReasonSql
		+ QString(", %1, %2, '%3', '%4');")
			.arg(
						resolvedSql,
						closedSql,
						nowUtc,
						nowUtc);

	combinedQuery += QStringLiteral("\n") + CreateExtendedFieldsUpdateQuery(*ticketPtr, QString::fromUtf8(ticketId));
	combinedQuery += CreateAssigneesQuery(QString::fromUtf8(ticketId), ticketPtr->GetAssigneeIds());

	// INSERT into TicketEntityReferences junction table using entity reference IDs
	const QByteArrayList entityRefIds = ticketPtr->GetEntityReferences();
	for (const QByteArray& refId : entityRefIds){
		QString escapedRefId = QString::fromUtf8(refId);
		escapedRefId.replace('\'', "''");
		combinedQuery += QString(
			"\nINSERT INTO \"TicketEntityReferences\" "
			"(\"TicketId\", \"EntityReferenceId\", \"CreatedAt\") "
			"VALUES('%1', '%2', '%3');")
			.arg(
						imtdb::EscapeSql(QString::fromUtf8(ticketId)),
						escapedRefId,
						nowUtc);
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
	const QString assigneesSql = imtdb::SqlLiteral(assigneeIdsStr);
	const QString convSql = imtdb::SqlLiteralOrNull(conversationId);
	const QString msgSql = imtdb::SqlLiteralOrNull(messageId);
	const QString resolvedSql = imtdb::SqlLiteralOrNull(resolvedAt);
	const QString closedSql = imtdb::SqlLiteralOrNull(closedAt);

	const QString lockReasonSql = imtdb::SqlLiteralOrNull(ticketPtr->GetLockReason());

	const QString nowUtc = imtdb::UtcNow();

	QString combinedQuery;

	combinedQuery += QStringLiteral("UPDATE \"Tickets\" SET \"Title\"=") + imtdb::SqlLiteral(ticketPtr->GetTitle())
		+ QStringLiteral(", \"Description\"=") + imtdb::SqlLiteral(ticketPtr->GetDescription())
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
			.arg(
						QString::number(int(ticketPtr->GetTicketType())),
						QString::number(int(ticketPtr->GetStatus())),
						QString::number(int(ticketPtr->GetStateReason())),
						QString::number(int(ticketPtr->GetPriority())),
						assigneesSql,
						convSql,
						msgSql,
						ticketPtr->IsLocked() ? "TRUE" : "FALSE")
		+ lockReasonSql
		+ QString(
			", \"ResolvedAt\"=%1, "
			"\"ClosedAt\"=%2, "
			"\"UpdatedAt\"='%3' "
			"WHERE \"Id\"='%4';")
			.arg(
						resolvedSql,
						closedSql,
						nowUtc,
						imtdb::EscapeSql(QString::fromUtf8(objectId)));

	combinedQuery += QStringLiteral("\n") + CreateExtendedFieldsUpdateQuery(*ticketPtr, QString::fromUtf8(objectId));
	combinedQuery += CreateAssigneesQuery(QString::fromUtf8(objectId), ticketPtr->GetAssigneeIds());

	// Delete old junction rows and re-insert entity references using IDs
	combinedQuery += QString(
		"\nDELETE FROM \"TicketEntityReferences\" WHERE \"TicketId\"='%1';")
		.arg(imtdb::EscapeSql(QString::fromUtf8(objectId)));

	const QByteArrayList entityRefIds = ticketPtr->GetEntityReferences();
	for (const QByteArray& refId : entityRefIds){
		QString escapedRefId = QString::fromUtf8(refId);
		escapedRefId.replace('\'', "''");
		combinedQuery += QString(
			"\nINSERT INTO \"TicketEntityReferences\" "
			"(\"TicketId\", \"EntityReferenceId\", \"CreatedAt\") "
			"VALUES('%1', '%2', '%3');")
			.arg(
						imtdb::EscapeSql(QString::fromUtf8(objectId)),
						escapedRefId,
						nowUtc);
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

	// Delete junction records first, then the tickets
	return QStringLiteral("DELETE FROM \"TicketEntityReferences\" WHERE \"TicketId\" IN (%1);\n"
		"DELETE FROM \"TicketAssignees\" WHERE \"TicketId\" IN (%1);\n"
		"DELETE FROM \"Tickets\" WHERE \"Id\" IN (%1);")
		.arg(imtdb::SqlValueList(objectIds))
		.toUtf8();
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

	return (QStringLiteral(R"(UPDATE "Tickets" SET "Title"=)") + imtdb::SqlLiteral(newObjectName)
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

	return (QStringLiteral(R"(UPDATE "Tickets" SET "Description"=)") + imtdb::SqlLiteral(description)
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
	if (!TableExists(QStringLiteral("TicketEntityReferences"))){
		ExecuteTableScript(QByteArrayLiteral("CreateTicketEntityReferencesTable.sql"), QStringLiteral("TicketEntityReferences"));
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
	EnsureAssigneesTable();
}


QString CSupportTicketDbDelegateComp::GetCreationTimeColumn() const
{
	return QStringLiteral("CreatedAt");
}


// The conditions belong to the selection itself: the pages are cut from the visible tickets, and only these are counted
bool CSupportTicketDbDelegateComp::CreateCustomFilterConditions(const iprm::IParamsSet& filterParams, QStringList& conditions) const
{
	if (imtbase::HasParameterOfAnotherType<iprm::IIdParam>(filterParams, QByteArrayLiteral("ConnectorFilter"))
				|| imtbase::HasParameterOfAnotherType<imtauth::IUserGroupFilter>(filterParams, QByteArrayLiteral("GroupFilter"))){
		return false;
	}

	// The server of a product sees the tickets that came through it
	iprm::TParamsPtr<iprm::IIdParam> connectorFilterParamPtr(&filterParams, "ConnectorFilter", false);
	if (connectorFilterParamPtr.IsValid()){
		const QString connectorId = QString::fromUtf8(connectorFilterParamPtr->GetId());
		conditions << (connectorId.isEmpty()
					? QStringLiteral("1=0")
					: QStringLiteral(R"("ConnectorId"='%1')").arg(imtdb::EscapeSql(connectorId)));

		return true;
	}

	iprm::TParamsPtr<imtauth::IUserGroupFilter> groupFilterParamPtr(&filterParams, "GroupFilter", false);
	if (groupFilterParamPtr.IsValid()){
		const QString visibilityCondition = CreateVisibilityCondition(
					groupFilterParamPtr->GetUserId(),
					groupFilterParamPtr->GetGroupIds());
		conditions << (visibilityCondition.isEmpty() ? QStringLiteral("1=0") : visibilityCondition);
	}

	return true;
}


} // namespace imtdeskdb
