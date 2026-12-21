// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QHash>
#include <QtCore/QSet>
#include <QtSql/QSqlQuery>

// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtdb/IDatabaseEngine.h>
#include <imtdb/ISqlDatabaseObjectDelegate.h>
#include <imtnotify/INotificationInboxController.h>


namespace imtnotifydb
{


/**
	The changes of the notifications in the tables "UserNotifications" and "UserNotificationDedupKeys" of PostgreSQL or
	SQLite (created by CNotificationDbDelegateComp). Every change is one statement, so concurrent senders cannot lose
	an event; the changed rows come back with RETURNING and are told as NotificationChange.
	It has to be wrapped as a model (icomp::TModelCompWrap) for the publisher of the changes.
*/
class CSqlNotificationInboxControllerComp:
			public ilog::CLoggerComponentBase,
			virtual public imtnotify::INotificationInboxController
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CSqlNotificationInboxControllerComp);
		I_REGISTER_INTERFACE(imtnotify::INotificationInboxController);
		I_REGISTER_INTERFACE(istd::IChangeable);
		I_ASSIGN(m_databaseEngineCompPtr, "DatabaseEngine", "Database engine of the notification tables", true, "DatabaseEngine");
		I_ASSIGN(m_tableDelegateCompPtr, "TableDelegate", "Delegate that creates the notification tables, it is created before the first statement", true, "TableDelegate");
	I_END_COMPONENT;

	// reimplemented (imtnotify::INotificationInboxController)
	virtual bool Store(const imtnotify::INotification& notification, const QByteArray& dedupKey, bool& isStored) override;
	virtual bool StoreForRecipients(
				const imtnotify::INotification& notification,
				const QByteArrayList& recipientIds,
				const QByteArray& dedupKey,
				QByteArrayList& storedRecipientIds) override;
	virtual bool MarkRead(const imtnotify::NotificationScope& scope, const QByteArrayList& ids, QByteArrayList& changedIds) override;
	virtual bool MarkAllRead(const imtnotify::NotificationScope& scope, const QDateTime& createdUntil, QByteArrayList& changedIds) override;
	virtual bool MarkDelivered(const imtnotify::NotificationScope& scope, const QByteArrayList& ids, QByteArrayList& changedIds) override;
	virtual bool MarkAllDelivered(const imtnotify::NotificationScope& scope, const QDateTime& createdUntil, QByteArrayList& changedIds) override;
	virtual bool Remove(const imtnotify::NotificationScope& scope, const QByteArrayList& ids, QByteArrayList& removedIds) override;
	virtual bool RemoveGroup(const QByteArray& productId, const QByteArray& tenantId, const QByteArray& groupKey, const QByteArrayList& userIds) override;
	virtual bool RemoveGroupExcept(const QByteArray& productId, const QByteArray& tenantId, const QByteArray& groupKey, const QByteArrayList& retainedUserIds) override;
	virtual bool RemoveUserNotifications(const QByteArray& tenantId, const QByteArray& userId) override;
	virtual bool RemoveExpired(const QDateTime& createdBefore, int maxCount, bool& isComplete) override;

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;

private:
	/**
		The event of a notification: added to the open group of its inbox, else a new notification.
	*/
	bool StoreEvent(const imtnotify::INotification& notification, QByteArray& notificationId, imtnotify::NotificationChange::Kind& kind);

	/**
		A new notification; an empty id if the inbox already has an open notification of its group.
	*/
	bool InsertNotification(const imtnotify::INotification& notification, QByteArray& notificationId);

	/**
		The event added to the open notification of its group; an empty id if the inbox has none.
	*/
	bool UpdateGroup(const imtnotify::INotification& notification, QByteArray& notificationId);

	bool ClaimDedupKey(const imtnotify::NotificationScope& scope, const QByteArray& dedupKey, bool& isNew);

	/**
		The dedup key claimed in the inboxes of several recipients of one tenant and product.
		\param newRecipientIds	the recipients whose inbox did not have the key.
	*/
	bool ClaimDedupKeys(
				const imtnotify::NotificationScope& scope,
				const QByteArrayList& recipientIds,
				const QByteArray& dedupKey,
				QByteArrayList& newRecipientIds);

	/**
		The recipients whose inbox has an open notification of the group.
	*/
	bool SelectOpenGroups(
				const imtnotify::NotificationScope& scope,
				const QByteArray& groupKey,
				const QByteArrayList& recipientIds,
				QSet<QByteArray>& groupRecipientIds);

	/**
		A new notification for each recipient in one statement, by recipient; a recipient whose inbox has an open
		notification of the group gets none.
	*/
	bool InsertNotifications(
				const imtnotify::INotification& notification,
				const QByteArrayList& recipientIds,
				QHash<QByteArray, QByteArray>& notificationIds);
	bool ExecQuery(const QString& query, const QVariantMap& bindValues, QSqlQuery& sqlQuery) const;
	bool ReadIds(QSqlQuery& sqlQuery, QByteArrayList& ids) const;

	/**
		Update the notifications of an inbox matching a condition, by their ids or all of them (ids == nullptr).
	*/
	bool UpdateInbox(
				const imtnotify::NotificationScope& scope,
				const QByteArrayList* idsPtr,
				const QString& setClause,
				const QString& condition,
				const QVariantMap& conditionValues,
				imtnotify::NotificationChange::Kind kind,
				QByteArrayList& changedIds,
				bool isPublished,
				const QDateTime& createdUntil = QDateTime());

	/**
		Read the rows of a statement returning "Id", "ProductId", "TenantId", "RecipientId" and tell one change per inbox.
	*/
	bool ReadChangedRows(
				QSqlQuery& sqlQuery,
				imtnotify::NotificationChange::Kind kind,
				QByteArrayList& changedIds,
				const QDateTime& createdUntil = QDateTime());

	struct InboxChange
	{
		imtnotify::NotificationScope scope;
		QByteArrayList ids;
	};

	/**
		The changed rows grouped by inbox, told later: a change made in a transaction is told after its commit.
	*/
	bool ReadInboxChanges(QSqlQuery& sqlQuery, QByteArrayList& changedIds, QList<InboxChange>& changes) const;
	void PublishChanges(imtnotify::NotificationChange::Kind kind, const QList<InboxChange>& changes, const QDateTime& createdUntil = QDateTime());

	/**
		Remove the dedup keys and the notifications matching the conditions in one transaction.
	*/
	bool RemoveWithKeys(const QString& keyCondition, const QString& condition, const QVariantMap& bindValues);
	void PublishChange(
				imtnotify::NotificationChange::Kind kind,
				const imtnotify::NotificationScope& scope,
				const QByteArrayList& ids,
				const QDateTime& createdUntil = QDateTime());

private:
	I_REF(imtdb::IDatabaseEngine, m_databaseEngineCompPtr);
	I_REF(imtdb::ISqlDatabaseObjectDelegate, m_tableDelegateCompPtr);
};


} // namespace imtnotifydb


