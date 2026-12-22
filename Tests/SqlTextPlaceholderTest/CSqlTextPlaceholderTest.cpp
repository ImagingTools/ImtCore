// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CSqlTextPlaceholderTest.h"


// Qt includes
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>

// ACF includes
#include <icomp/CComponentBase.h>
#include <icomp/TSimComponentWrap.h>
#include <iprm/CParamsSet.h>
#include <iprm/CTextParam.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CCrossTenantMessage.h>
#include <imtauth/COrderRequest.h>
#include <imtauth/CTenantConnection.h>
#include <imtauth/CTenantConnectionCode.h>
#include <imtauth/CTenantConnectionRequest.h>
#include <imtauth/CTenantInfo.h>
#include <imtauth/CTenantInvitation.h>
#include <imtauth/CUserSettings.h>
#include <imtauthdb/CCrossTenantMessageDbDelegateComp.h>
#include <imtauthdb/COrderRequestDbDelegateComp.h>
#include <imtauthdb/CTenantConnectionCodeDbDelegateComp.h>
#include <imtauthdb/CTenantConnectionDbDelegateComp.h>
#include <imtauthdb/CTenantConnectionRequestDbDelegateComp.h>
#include <imtauthdb/CTenantDbDelegateComp.h>
#include <imtauthdb/CTenantInvitationDbDelegateComp.h>
#include <imtauthdb/CUsersSettingsDatabaseDelegateComp.h>
#include <imtbase/CObjectCollection.h>
#include <imtchat/CChatMessageComp.h>
#include <imtchat/CConversationComp.h>
#include <imtchatdb/CConversationDbDelegateComp.h>
#include <imtchatdb/CMessageDbDelegateComp.h>
#include <imtchatdb/CMessageStatusDbDelegateComp.h>
#include <imtchatdb/CParticipantDbDelegateComp.h>
#include <imtdb/imtdb.h>
#include <imtdesk/CSupportTicketComp.h>
#include <imtdesk/CTicketActionComp.h>
#include <imtdeskdb/CSupportTicketDbDelegateComp.h>
#include <imtdeskdb/CTicketActionDbDelegateComp.h>
#include <imthype/CJobTicket.h>
#include <imthypedb/CJobTicketDatabaseDelegateComp.h>


namespace
{


// Every place marker a statement of the delegates has, with a quote
QString MarkerText(const QString& name)
{
	QString retVal = name + QStringLiteral(" 'quoted'");
	for (int i = 1; i <= 20; ++i){
		retVal += QStringLiteral(" %") + QString::number(i);
	}

	return retVal;
}


bool HasLiteral(const QByteArray& query, const QString& text)
{
	return query.contains(imtdb::SqlLiteral(text).toUtf8());
}


template <class Delegate>
struct TDelegate
{
	icomp::TSimSharedComponentPtr<Delegate> component;
	imtbase::CObjectCollection collection;

	explicit TDelegate(const QByteArray& tableName)
	{
		component->SetIdAttr("TableName", tableName);
		component->InitComponent();
	}

	QByteArray Insert(const QByteArray& typeId, const istd::IChangeable& object)
	{
		return component->CreateNewObjectQuery(typeId, "id", QString(), QString(), &object, nullptr).query;
	}

	QByteArray Update(const istd::IChangeable& object)
	{
		return component->CreateUpdateObjectQuery(collection, "id", object, nullptr);
	}

	QByteArray Rename(const QString& name)
	{
		return component->CreateRenameObjectQuery(collection, "id", name, nullptr);
	}
};


/**
	The table of the ticket actions in memory.
*/
class CTicketActionsDatabase
{
public:
	CTicketActionsDatabase()
		:m_database(QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), s_connectionName))
	{
		m_database.setDatabaseName(QStringLiteral(":memory:"));
		m_database.open();
		Exec(R"(CREATE TABLE "TicketActions" ("Id" TEXT, "TicketId" TEXT, "UserId" TEXT, "UserName" TEXT, "ActionTypeId" TEXT, )"
			 R"("ActionTypeName" TEXT, "ActionTypeDescription" TEXT, "Timestamp" TEXT, "ActionData" TEXT))");
	}

	~CTicketActionsDatabase()
	{
		m_database.close();
		m_database = QSqlDatabase();
		QSqlDatabase::removeDatabase(s_connectionName);
	}

	bool Exec(const QByteArray& statement)
	{
		QSqlQuery query(m_database);
		if (!query.exec(QString::fromUtf8(statement))){
			qWarning() << statement << query.lastError().text();

			return false;
		}

		return true;
	}

	QStringList ReadRow()
	{
		QStringList retVal;
		QSqlQuery query(m_database);
		if (query.exec(QStringLiteral(
						R"(SELECT "Id", "TicketId", "UserId", "UserName", "ActionTypeId", "ActionTypeName", "ActionTypeDescription", "Timestamp" )"
						R"(FROM "TicketActions")")) && query.next()){
			for (int i = 0; i < 8; ++i){
				retVal << query.value(i).toString();
			}
		}

		return retVal;
	}

private:
	static const inline QString s_connectionName = QStringLiteral("TicketActions");

	QSqlDatabase m_database;
};


typedef icomp::TSimSharedComponentPtr<imtdesk::CTicketActionComp> TicketActionPtr;


void FillAction(
			TicketActionPtr& action,
			const QByteArray& userId,
			const QString& userName,
			const QByteArray& typeId,
			const QString& typeName,
			const QString& description)
{
	action->SetTicketId("ticket");
	action->SetUserInfo(imtauth::IUserRecentAction::UserInfo(userId, userName));
	action->SetActionTypeInfo(imtauth::IUserRecentAction::ActionTypeInfo(typeId, typeName, description));
	action->SetTimestamp(QDateTime(QDate(2026, 12, 22), QTime(10, 0), Qt::UTC));
}


class CTestUserSettings: public imtauth::CUserSettings
{
public:
	explicit CTestUserSettings(const QString& text)
	{
		std::unique_ptr<iprm::CTextParam> textPtr(new iprm::CTextParam());
		textPtr->SetText(text);
		std::unique_ptr<iprm::CParamsSet> paramsPtr(new iprm::CParamsSet());
		paramsPtr->SetEditableParameter("Text", textPtr.release(), true);
		m_settingsPtr = iprm::IParamsSetSharedPtr::CreateFromUnique(iprm::IParamsSetUniquePtr(paramsPtr.release()));

		SetUserId("user");
	}
};


// A collection with one job ticket: the delegate reads it before it renames it
class CJobTicketCollection: public imtbase::CObjectCollection
{
public:
	bool GetObjectData(const Id& /*objectId*/, DataPtr& dataPtr, const iprm::IParamsSet* /*dataConfigurationPtr*/) const override
	{
		istd::IChangeableUniquePtr ticketPtr(new imthype::CJobTicket());
		dataPtr.FromUnique(std::move(ticketPtr));

		return true;
	}
};


} // namespace


// private slots

void CSqlTextPlaceholderTest::testTicketAction_TextIsStoredAsTyped()
{
	TDelegate<imtdeskdb::CTicketActionDbDelegateComp> delegate("TicketActions");
	CTicketActionsDatabase database;

	const QStringList inserted = {
		QStringLiteral("id"), QStringLiteral("ticket"), MarkerText("user"), MarkerText("name"), MarkerText("type"), MarkerText("type name"),
		MarkerText("description"), QStringLiteral("2026-12-22T10:00:00Z")};
	TicketActionPtr action;
	action->InitComponent();
	FillAction(action, inserted[2].toUtf8(), inserted[3], inserted[4].toUtf8(), inserted[5], inserted[6]);
	QVERIFY(database.Exec(delegate.Insert("TicketAction", action.GetImpl())));
	QCOMPARE(database.ReadRow(), inserted);

	const QStringList updated = {
		QStringLiteral("id"), QStringLiteral("ticket"), MarkerText("user 2"), MarkerText("name 2"), MarkerText("type 2"), MarkerText("type name 2"),
		MarkerText("description 2"), QStringLiteral("2026-12-22T10:00:00Z")};
	FillAction(action, updated[2].toUtf8(), updated[3], updated[4].toUtf8(), updated[5], updated[6]);
	QVERIFY(database.Exec(delegate.Update(action.GetImpl())));
	QCOMPARE(database.ReadRow(), updated);
}


void CSqlTextPlaceholderTest::testTicketAction_QuotedValueIsNotTakenIntoTheText()
{
	TDelegate<imtdeskdb::CTicketActionDbDelegateComp> delegate("TicketActions");
	CTicketActionsDatabase database;

	// The name would take the description in with its quotes, the description would become SQL
	const QString description = QStringLiteral("||(SELECT 'injected')||");
	TicketActionPtr action;
	action->InitComponent();
	FillAction(action, "user", QStringLiteral("%7"), "type", QStringLiteral("type name"), description);
	QVERIFY(database.Exec(delegate.Insert("TicketAction", action.GetImpl())));
	QCOMPARE(database.ReadRow().value(3), QStringLiteral("%7"));
	QCOMPARE(database.ReadRow().value(6), description);

	FillAction(action, "user", QStringLiteral("%5"), "type", QStringLiteral("type name"), description);
	QVERIFY(database.Exec(delegate.Update(action.GetImpl())));
	QCOMPARE(database.ReadRow().value(3), QStringLiteral("%5"));
	QCOMPARE(database.ReadRow().value(6), description);
}


void CSqlTextPlaceholderTest::testTicket_IdsAreStoredAsGiven()
{
	TDelegate<imtdeskdb::CSupportTicketDbDelegateComp> delegate("Tickets");

	icomp::TSimSharedComponentPtr<imtdesk::CSupportTicketComp> ticket;
	ticket->InitComponent();
	ticket->SetTitle(MarkerText("title"));
	ticket->SetDescription(MarkerText("description"));
	ticket->SetAssigneeIds({MarkerText("assignee").toUtf8()});
	ticket->SetConversationId(MarkerText("conversation").toUtf8());
	ticket->SetMessageId(MarkerText("message").toUtf8());
	ticket->SetLockReason(MarkerText("reason"));
	ticket->SetResolvedAt(MarkerText("resolved"));
	ticket->SetClosedAt(MarkerText("closed"));
	ticket->SetEntityReferences({MarkerText("reference").toUtf8()});

	for (const QByteArray& query : {delegate.Insert("Ticket", ticket.GetImpl()), delegate.Update(ticket.GetImpl())}){
		for (const char* name : {"title", "description", "assignee", "conversation", "message", "reason", "resolved", "closed", "reference"}){
			QVERIFY2(HasLiteral(query, MarkerText(name)), name);
		}
	}
}


void CSqlTextPlaceholderTest::testTenant_NameAndDescription()
{
	TDelegate<imtauthdb::CTenantDbDelegateComp> delegate("Tenants");

	imtauth::CTenantInfo tenant;
	tenant.SetTenantName(MarkerText("name"));
	tenant.SetTenantDescription(MarkerText("description"));

	for (const QByteArray& query : {delegate.Insert("Tenant", tenant), delegate.Update(tenant)}){
		QVERIFY(HasLiteral(query, MarkerText("name")));
		QVERIFY(HasLiteral(query, MarkerText("description")));
	}
}


void CSqlTextPlaceholderTest::testTenant_PermissionsTableHasADefaultName()
{
	// The name of the table is not set
	TDelegate<imtauthdb::CTenantDbDelegateComp> delegate("Tenants");

	imtauth::CTenantInfo tenant;
	tenant.SetTenantName(QStringLiteral("name"));
	tenant.SetTenantPermissions({"permission"});

	QVERIFY(delegate.Insert("Tenant", tenant).contains(R"(INSERT INTO "TenantPermissions")"));

	const QByteArray updateQuery = delegate.Update(tenant);
	QVERIFY(updateQuery.contains(R"(DELETE FROM "TenantPermissions")"));
	QVERIFY(updateQuery.contains(R"(INSERT INTO "TenantPermissions")"));
}


void CSqlTextPlaceholderTest::testTenantConnection_Ids()
{
	TDelegate<imtauthdb::CTenantConnectionDbDelegateComp> delegate("TenantConnections");

	imtauth::CTenantConnection connection;
	connection.SetTenantAId(MarkerText("a").toUtf8());
	connection.SetTenantBId(MarkerText("b").toUtf8());
	connection.SetCreatedAt(MarkerText("created"));
	connection.SetUpdatedAt(MarkerText("updated"));

	const QByteArray insertQuery = delegate.Insert("TenantConnection", connection);
	for (const char* name : {"a", "b", "created", "updated"}){
		QVERIFY2(HasLiteral(insertQuery, MarkerText(name)), name);
	}

	QVERIFY(HasLiteral(delegate.Update(connection), MarkerText("updated")));
}


void CSqlTextPlaceholderTest::testTenantConnectionCode_Code()
{
	TDelegate<imtauthdb::CTenantConnectionCodeDbDelegateComp> delegate("TenantConnectionCodes");

	imtauth::CTenantConnectionCode code;
	code.SetTenantId("tenant");
	code.SetConnectionCode(MarkerText("code"));
	code.SetCreatedAt(MarkerText("created"));

	const QByteArray insertQuery = delegate.Insert("TenantConnectionCode", code);
	QVERIFY(HasLiteral(insertQuery, MarkerText("code")));
	QVERIFY(HasLiteral(insertQuery, MarkerText("created")));
	QVERIFY(HasLiteral(delegate.Update(code), MarkerText("code")));
}


void CSqlTextPlaceholderTest::testTenantInvitation_IdsAndTimes()
{
	TDelegate<imtauthdb::CTenantInvitationDbDelegateComp> delegate("TenantInvitations");

	imtauth::CTenantInvitation invitation;
	invitation.SetUserId(MarkerText("user").toUtf8());
	invitation.SetTenantId(MarkerText("tenant").toUtf8());
	invitation.SetInvitedByUserId(MarkerText("inviter").toUtf8());
	invitation.SetCreatedAt(MarkerText("created"));
	invitation.SetUpdatedAt(MarkerText("updated"));
	invitation.SetExpiresAt(MarkerText("expires"));
	invitation.SetAcceptedAt(MarkerText("accepted"));
	invitation.SetRejectedAt(MarkerText("rejected"));
	invitation.SetRevokedAt(MarkerText("revoked"));
	invitation.SetRevokedByUserId(MarkerText("revoker").toUtf8());
	invitation.SetLastSentAt(MarkerText("sent"));

	const QByteArray insertQuery = delegate.Insert("TenantInvitation", invitation);
	for (const char* name : {"user", "tenant", "inviter", "created"}){
		QVERIFY2(HasLiteral(insertQuery, MarkerText(name)), name);
	}

	for (const QByteArray& query : {insertQuery, delegate.Update(invitation)}){
		for (const char* name : {"updated", "expires", "accepted", "rejected", "revoked", "revoker", "sent"}){
			QVERIFY2(HasLiteral(query, MarkerText(name)), name);
		}
	}
}


void CSqlTextPlaceholderTest::testTenantConnectionRequest_Message()
{
	TDelegate<imtauthdb::CTenantConnectionRequestDbDelegateComp> delegate("TenantConnectionRequests");

	imtauth::CTenantConnectionRequest request;
	request.SetMessage(MarkerText("message"));
	QVERIFY(HasLiteral(delegate.Insert("TenantConnectionRequest", request), MarkerText("message")));
	QVERIFY(HasLiteral(delegate.Update(request), MarkerText("message")));
}


void CSqlTextPlaceholderTest::testCrossTenantMessage_PayloadAndError()
{
	TDelegate<imtauthdb::CCrossTenantMessageDbDelegateComp> delegate("CrossTenantMessages");

	imtauth::CrossTenantMessageInfo info;
	info.targetObjectId = MarkerText("target").toUtf8();
	info.customType = MarkerText("type");
	info.payload = MarkerText("payload").toUtf8();
	info.errorMessage = MarkerText("error");
	imtauth::CCrossTenantMessage message;
	message.SetMessageInfo(info);

	const QByteArray insertQuery = delegate.Insert("CrossTenantMessage", message);
	QVERIFY(HasLiteral(insertQuery, MarkerText("target")));
	QVERIFY(HasLiteral(insertQuery, MarkerText("type")));
	QVERIFY(HasLiteral(insertQuery, MarkerText("payload")));
	QVERIFY(HasLiteral(insertQuery, MarkerText("error")));

	const QByteArray updateQuery = delegate.Update(message);
	QVERIFY(HasLiteral(updateQuery, MarkerText("target")));
	QVERIFY(HasLiteral(updateQuery, MarkerText("error")));
}


void CSqlTextPlaceholderTest::testOrderRequest_Notes()
{
	TDelegate<imtauthdb::COrderRequestDbDelegateComp> delegate("OrderRequests");

	imtauth::OrderRequestInfo info;
	info.articleNumber = MarkerText("article");
	info.note = MarkerText("note");
	info.statusNote = MarkerText("status");
	imtauth::COrderRequest request;
	request.SetOrderRequestInfo(info);

	const QByteArray insertQuery = delegate.Insert("OrderRequest", request);
	QVERIFY(HasLiteral(insertQuery, MarkerText("article")));
	QVERIFY(HasLiteral(insertQuery, MarkerText("note")));
	QVERIFY(HasLiteral(insertQuery, MarkerText("status")));
	QVERIFY(HasLiteral(delegate.Update(request), MarkerText("status")));
}


void CSqlTextPlaceholderTest::testUserSettings_SettingsText()
{
	TDelegate<imtauthdb::CUsersSettingsDatabaseDelegateComp> delegate("UserSettings");

	// The settings are stored as XML, so only the markers are looked for
	const QString text = QStringLiteral("rate %1 %2 %3 end");
	const CTestUserSettings settings(text);
	QVERIFY(delegate.Insert("UserSettings", settings).contains(text.toUtf8()));
	QVERIFY(delegate.Update(settings).contains(text.toUtf8()));
}


void CSqlTextPlaceholderTest::testConversation_Name()
{
	TDelegate<imtchatdb::CConversationDbDelegateComp> delegate("Conversations");

	icomp::TSimSharedComponentPtr<imtchat::CConversationComp> conversation;
	conversation->InitComponent();
	conversation->SetName(MarkerText("name"));
	QVERIFY(HasLiteral(delegate.Insert("Conversation", conversation.GetImpl()), MarkerText("name")));
	QVERIFY(HasLiteral(delegate.Update(conversation.GetImpl()), MarkerText("name")));
	QVERIFY(HasLiteral(delegate.Rename(MarkerText("name")), MarkerText("name")));
}


void CSqlTextPlaceholderTest::testMessage_ContentAndIds()
{
	TDelegate<imtchatdb::CMessageDbDelegateComp> delegate("Messages");

	icomp::TSimSharedComponentPtr<imtchat::CChatMessageComp> message;
	message->InitComponent();
	message->SetConversationId(MarkerText("conversation").toUtf8());
	message->SetSenderId(MarkerText("sender").toUtf8());
	message->SetContent(MarkerText("content"));
	message->SetReplyToId(MarkerText("reply").toUtf8());
	message->SetAttachmentIds({MarkerText("attachment").toUtf8()});

	const QByteArray insertQuery = delegate.Insert("ChatMessage", message.GetImpl());
	for (const char* name : {"conversation", "sender", "content", "reply", "attachment"}){
		QVERIFY2(HasLiteral(insertQuery, MarkerText(name)), name);
	}

	const QByteArray updateQuery = delegate.Update(message.GetImpl());
	QVERIFY(HasLiteral(updateQuery, MarkerText("content")));
	QVERIFY(HasLiteral(updateQuery, MarkerText("attachment")));
}


void CSqlTextPlaceholderTest::testMessageStatus_Ids()
{
	TDelegate<imtchatdb::CMessageStatusDbDelegateComp> delegate("MessageStatus");

	const QByteArray query = delegate.component->CreateUpsertStatusQuery(MarkerText("message").toUtf8(), MarkerText("user").toUtf8(), 2);
	QVERIFY(HasLiteral(query, MarkerText("message")));
	QVERIFY(HasLiteral(query, MarkerText("user")));
	QVERIFY(query.contains(R"("Status"=2)"));
}


void CSqlTextPlaceholderTest::testParticipant_Ids()
{
	TDelegate<imtchatdb::CParticipantDbDelegateComp> delegate("ConversationParticipants");

	const QByteArray conversationId = MarkerText("conversation").toUtf8();
	const QByteArray userId = MarkerText("user").toUtf8();
	for (const QByteArray& query : {
				delegate.component->CreateAddParticipantQuery(conversationId, userId),
				delegate.component->CreateRemoveParticipantQuery(conversationId, userId)}){
		QVERIFY(HasLiteral(query, MarkerText("conversation")));
		QVERIFY(HasLiteral(query, MarkerText("user")));
	}
}


void CSqlTextPlaceholderTest::testJobTicket_NameAndParams()
{
	TDelegate<imthypedb::CJobTicketDatabaseDelegateComp> delegate("JobTickets");

	imthype::CJobTicket ticket;
	ticket.SetTypeId("type");
	ticket.SetJobName(MarkerText("name"));
	ticket.SetContextId(MarkerText("context").toUtf8());

	for (const QByteArray& query : {delegate.Insert("type", ticket), delegate.Update(ticket)}){
		QVERIFY(HasLiteral(query, MarkerText("name")));
		QVERIFY(HasLiteral(query, MarkerText("context")));
	}

	const CJobTicketCollection collection;
	QVERIFY(HasLiteral(delegate.component->CreateRenameObjectQuery(collection, "id", MarkerText("name"), nullptr), MarkerText("name")));
}


I_ADD_TEST(CSqlTextPlaceholderTest);


