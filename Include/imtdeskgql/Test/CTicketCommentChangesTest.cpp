// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CTicketCommentChangesTest.h"


// Qt includes
#include <QtTest/QtTest>

// ACF includes
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtdeskgql/CTicketCommentChanges.h>


namespace
{


class CChatService: public imtchat::IChatService
{
public:
	QByteArray SendMessage(const QByteArray& conversationId, const QByteArray& userId, const QString& content,
				const QByteArrayList&, const QByteArrayList& attachments, const QByteArray& replyToId) override
	{
		++sendCount;
		return conversationId == "ticket" && userId == "author" && content == QStringLiteral("text")
					&& attachments == QByteArrayList({"file"}) && replyToId == "parent" ? QByteArray("sent") : QByteArray();
	}

	bool DeleteMessage(const QByteArray&, const QByteArray&) override
	{
		++deleteCount;
		return false;
	}

	bool EditMessage(const QByteArray&, const QByteArray&, const QString&, const QByteArrayList&) override { return false; }
	QByteArrayList GetMessages(const QByteArray&, int, int) const override { return {}; }
	QByteArray CreateConversation(const QString&, int, const QByteArrayList&) override { return {}; }
	QByteArrayList GetConversations(int, int) const override { return {}; }
	bool MarkMessageRead(const QByteArray&, const QByteArray&) override { return false; }

	int sendCount = 0;
	int deleteCount = 0;
};


} // namespace


void CTicketCommentChangesTest::FailedSaveThenRetryTest()
{
	CChatService chat;
	QString error;
	imtdeskgql::CTicketCommentChanges::Change change;
	change.content = QStringLiteral("text");
	change.attachmentIds = {"file"};
	change.replyToId = "parent";

	// Discard the first request before Apply, as on failure of the document save.
	{
		imtdeskgql::CTicketCommentChanges first("ticket", "author", false);
		QVERIFY(first.Add(change, nullptr, error));
	}
	QCOMPARE(chat.sendCount, 0);

	imtdeskgql::CTicketCommentChanges retry("ticket", "author", false);
	QVERIFY(retry.Add(change, nullptr, error));
	QVERIFY(retry.Apply(chat));
	QCOMPARE(chat.sendCount, 1);
}


void CTicketCommentChangesTest::LockAfterDeletionTest()
{
	CChatService chat;
	QString error;
	imtdeskgql::CTicketCommentChanges changes("ticket", "author", true);
	imtdeskgql::CTicketCommentChanges::Change deleted;
	deleted.messageId = "removed";
	deleted.isDeleted = true;
	QVERIFY(changes.Add(deleted, nullptr, error));
	QVERIFY(changes.Apply(chat));
	QCOMPARE(chat.deleteCount, 0);

	const imtdeskgql::CTicketCommentChanges::StoredComment existing{"ticket", "author", QStringLiteral("old"), {}};
	QVERIFY(!changes.Add(deleted, &existing, error));

	imtdeskgql::CTicketCommentChanges::Change added;
	added.content = QStringLiteral("text");
	QVERIFY(!changes.Add(added, nullptr, error));
	QVERIFY(!error.isEmpty());
}


void CTicketCommentChangesTest::FailedSendTest()
{
	CChatService chat;
	QString error;
	imtdeskgql::CTicketCommentChanges changes("ticket", "author", false);
	imtdeskgql::CTicketCommentChanges::Change added;
	added.content = QStringLiteral("refused");
	QVERIFY(changes.Add(added, nullptr, error));
	QVERIFY(!changes.Apply(chat));
	QCOMPARE(chat.sendCount, 1);
}


void CTicketCommentChangesTest::RefuseForeignCommentTest()
{
	QString error;
	imtdeskgql::CTicketCommentChanges changes("ticket", "author", false);
	imtdeskgql::CTicketCommentChanges::Change change;
	change.messageId = "message";
	change.isDeleted = true;
	imtdeskgql::CTicketCommentChanges::StoredComment existing{"other", "author", QStringLiteral("text"), {}};
	QVERIFY(!changes.Add(change, &existing, error));
	existing.conversationId = "ticket";
	existing.senderId = "colleague";
	QVERIFY(!changes.Add(change, &existing, error));
	change.isDeleted = false;
	change.content = existing.content;
	QVERIFY(changes.Add(change, &existing, error));
}


void CTicketCommentChangesTest::FailedDeleteStopsSendTest()
{
	CChatService chat;
	QString error;
	imtdeskgql::CTicketCommentChanges changes("ticket", "author", false);
	imtdeskgql::CTicketCommentChanges::Change change;
	change.content = QStringLiteral("text");
	QVERIFY(changes.Add(change, nullptr, error));
	change.messageId = "message";
	change.isDeleted = true;
	const imtdeskgql::CTicketCommentChanges::StoredComment existing{"ticket", "author", QStringLiteral("old"), {}};
	QVERIFY(changes.Add(change, &existing, error));
	QVERIFY(!changes.Apply(chat));
	QCOMPARE(chat.deleteCount, 1);
	QCOMPARE(chat.sendCount, 0);
}


I_ADD_TEST(CTicketCommentChangesTest);
