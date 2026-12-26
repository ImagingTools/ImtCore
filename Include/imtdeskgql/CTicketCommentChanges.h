// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtchat/IChatService.h>


namespace imtdeskgql
{


/**
	Changes of one ticket conversation. Validate the entire representation before saving the ticket.
	Only send the messages once the ticket and its tasks have been saved.
*/
class CTicketCommentChanges
{
public:
	struct StoredComment
	{
		QByteArray conversationId;
		QByteArray senderId;
		QString content;
		QByteArrayList attachmentIds;
	};

	struct Change
	{
		QByteArray messageId;
		QString content;
		QByteArrayList attachmentIds;
		QByteArray replyToId;
		bool isDeleted = false;
	};

	CTicketCommentChanges(const QByteArray& conversationId, const QByteArray& userId, bool isLocked)
		:m_conversationId(conversationId), m_userId(userId), m_isLocked(isLocked)
	{
	}

	bool Add(const Change& change, const StoredComment* storedPtr, QString& errorMessage)
	{
		if (!change.messageId.isEmpty()){
			// A client sends all comments, even those deleted by a previous save.
			if (storedPtr == nullptr){
				return true;
			}

			if (storedPtr->conversationId != m_conversationId){
				errorMessage = QStringLiteral("This comment does not belong to the ticket.");
				return false;
			}

			if (!change.isDeleted && storedPtr->content == change.content && storedPtr->attachmentIds == change.attachmentIds){
				return true;
			}

			if (m_userId.isEmpty() || storedPtr->senderId != m_userId){
				errorMessage = QStringLiteral("Only the author can change or delete a comment.");
				return false;
			}
		}

		if (m_isLocked){
			errorMessage = QStringLiteral("This ticket is locked. Comments cannot be added or changed.");
			return false;
		}

		m_changes.append(change);

		return true;
	}

	bool Apply(imtchat::IChatService& chatService) const
	{
		// An unsuccessful edit or deletion must not cause a new message to be sent again on retry.
		for (const Change& change : m_changes){
			if (change.messageId.isEmpty()){
				continue;
			}

			const bool isSaved = change.isDeleted
						? chatService.DeleteMessage(change.messageId, m_userId)
						: chatService.EditMessage(change.messageId, m_userId, change.content, change.attachmentIds);
			if (!isSaved){
				return false;
			}
		}

		for (const Change& change : m_changes){
			if (change.messageId.isEmpty() && chatService.SendMessage(
						m_conversationId, m_userId, change.content, QByteArrayList(), change.attachmentIds, change.replyToId).isEmpty()){
				return false;
			}
		}

		return true;
	}

private:
	QByteArray m_conversationId;
	QByteArray m_userId;
	bool m_isLocked;
	QList<Change> m_changes;
};


} // namespace imtdeskgql
