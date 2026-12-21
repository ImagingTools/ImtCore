// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <atomic>

// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <iprm/IEnableableParam.h>

// ImtCore includes
#include <imtauth/IAuditLog.h>
#include <imtbase/IObjectCollection.h>


namespace imtauth
{


class CAuditMessage;


/**
	Audit log in a collection of a database (\see imtauthdb::CAuditMessageDbDelegateComp).

	- Each message is written as a new element; texts are cut and tokens, JWTs and hashes in them masked.
	- A message without an organization (a message of the server) is stored only with StoreServerMessages: no
	  organization reads it, and a message is never deleted, so by default the table holds the messages of the
	  organizations only.
	- As an ilog::IMessageConsumer (a base of IAuditLog) it takes the messages of any logger: an IAuditMessage as it is,
	  any other message as a message of the server of the log type DefaultLogType (with StoreServerMessages only).
	- A write made while this log writes on the same thread (a message logged during the write) is not made, and a
	  failed write is reported to the log of the component once, until a write succeeds again: a log that feeds this
	  consumer, on the same or on another thread, does not make a loop of writes and their reports.
	- An administrator can switch the log off (EnabledParam).
	- The messages are read by organization, log type, category, time and text, newest first.

	\ingroup Authentication
*/
class CAuditLogComp:
			public ilog::CLoggerComponentBase,
			virtual public IAuditLog
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	enum
	{
		MAX_FIELD_LENGTH = 256,
		MAX_TEXT_LENGTH = 2048
	};

	I_BEGIN_COMPONENT(CAuditLogComp);
		I_REGISTER_INTERFACE(IAuditLog);
		I_REGISTER_INTERFACE(ilog::IMessageConsumer);
		I_ASSIGN(m_messageCollectionCompPtr, "AuditMessageCollection", "Collection the messages are stored in", true, "AuditMessageCollection");
		I_ASSIGN(m_enabledParamCompPtr, "EnabledParam", "Switches the audit log on or off; on when not set", false, "EnabledParam");
		I_ASSIGN(m_defaultLogTypeAttrPtr, "DefaultLogType", "Log type of a message given as an ilog message without a log type", true, "Application");
		I_ASSIGN(m_minConsumedCategoryAttrPtr, "MinConsumedCategory", "Category from which the messages of a logger are taken (0 - none, 1 - info, 2 - warning, 3 - error, 4 - critical)", true, 1);
		I_ASSIGN(m_storeServerMessagesAttrPtr, "StoreServerMessages", "Also store the messages without an organization, such as those of a logger; no organization reads them, and they are never deleted", true, false);
	I_END_COMPONENT;

	/**
		The message as it is written: fields cut to their length, secrets in the texts masked, the time in UTC.
	*/
	static void PrepareMessage(CAuditMessage& message);

	// reimplemented (imtauth::IAuditLog)
	virtual bool AddAuditMessage(const IAuditMessage& message) override;
	virtual bool GetAuditMessages(
				const Query& query,
				int offset,
				int count,
				AuditMessages& messages,
				int* totalCountPtr = nullptr) const override;

	// reimplemented (ilog::IMessageConsumer)
	virtual bool IsMessageSupported(
				int messageCategory = -1,
				int messageId = -1,
				const istd::IInformationProvider* messagePtr = nullptr) const override;
	virtual void AddMessage(const MessagePtr& messagePtr) override;

private:
	bool IsEnabled() const;
	bool IsStored(const QByteArray& tenantId) const;

	I_REF(imtbase::IObjectCollection, m_messageCollectionCompPtr);
	I_REF(iprm::IEnableableParam, m_enabledParamCompPtr);
	I_ATTR(QByteArray, m_defaultLogTypeAttrPtr);
	I_ATTR(int, m_minConsumedCategoryAttrPtr);
	I_ATTR(bool, m_storeServerMessagesAttrPtr);

	// A failed write was reported, and no write succeeded since
	std::atomic<bool> m_isWriteErrorReported{false};
};


} // namespace imtauth


