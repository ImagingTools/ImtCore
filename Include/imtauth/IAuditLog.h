// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QDate>
#include <QtCore/QList>

// ACF includes
#include <ilog/IMessageConsumer.h>
#include <istd/TSmartPtr.h>

// ImtCore includes
#include <imtauth/IAuditMessage.h>


namespace imtauth
{


/**
	Audit log stored in a database: messages of several log types (\see AuditLogTypes), each of an organization or of
	the server. The log is append-only: a message is never changed.

	As an ilog::IMessageConsumer the log takes the messages of any logger: an IAuditMessage as it is, any other message
	as a message of the server of a default log type. A consumer may leave out messages (\see IsMessageSupported); a
	caller who must know whether a message was written uses AddAuditMessage. An implementation may leave out the
	messages of the server, which no organization reads.

	\ingroup Authentication
*/
class IAuditLog: virtual public ilog::IMessageConsumer
{
public:
	typedef istd::TSharedInterfacePtr<IAuditMessage> AuditMessagePtr;
	typedef QList<AuditMessagePtr> AuditMessages;

	/**
		Time span of the messages selected, counted back from now.
	*/
	enum Period
	{
		/// No limit, or the dates of the query
		P_ALL,
		P_HOUR,
		P_DAY,
		P_WEEK,
		P_MONTH,
		P_YEAR
	};

	struct Query
	{
		/// The messages of this organization; an empty ID selects the messages of the server
		QByteArray tenantId;
		/// The messages of this log type; empty for all types
		QByteArray logTypeId;
		/// The messages of this category and worse; IC_NONE for all
		istd::IInformationProvider::InformationCategory minCategory = istd::IInformationProvider::IC_NONE;
		/// Text found in the text, the event, the actor or the subject of a message
		QString text;
		Period period = P_ALL;
		/// First day of the messages (UTC), with period P_ALL
		QDate beginDate;
		/// Last day of the messages (UTC), with period P_ALL
		QDate endDate;
	};

	/**
		Write a message. A message of the server has no organization.
		\return False when the message was not written, the log is switched off, or it does not store the messages of
				the server.
	*/
	virtual bool AddAuditMessage(const IAuditMessage& message) = 0;

	/**
		Read the messages of a query, newest first.
		\param offset			Index of the first message.
		\param count			Most messages returned; negative for all.
		\param messages			[out] The messages read.
		\param totalCountPtr	[optional, out] The number of the messages of the query.
		\return False when the messages could not be selected: then the result is not complete. A single message that
				cannot be loaded is left out of the result, which is complete otherwise.
	*/
	virtual bool GetAuditMessages(
				const Query& query,
				int offset,
				int count,
				AuditMessages& messages,
				int* totalCountPtr = nullptr) const = 0;
};


} // namespace imtauth


