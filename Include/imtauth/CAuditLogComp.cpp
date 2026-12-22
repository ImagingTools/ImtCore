// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CAuditLogComp.h>


// Qt includes
#include <QtCore/QTimeZone>
#include <QtCore/QUuid>

// ACF includes
#include <istd/TDelPtr.h>
#include <imtbase/IObjectCollectionIterator.h>
#include <iprm/CParamsSet.h>

// ImtCore includes
#include <imtauth/CAuditMessage.h>
#include <imtauth/CSecurityAuditLogComp.h>
#include <imtbase/CComplexCollectionFilter.h>
#include <imtbase/CTimeFilterParam.h>


namespace imtauth
{


namespace
{


/**
	A write may log, and the log may give its messages to this log on the same thread: such a nested write is not made.
	A log that gives its messages on another thread is bounded by the report of a failed write, which is made once.
*/
thread_local bool s_isWriting = false;


class CWritingGuard
{
public:
	CWritingGuard()
		:m_isNested(s_isWriting)
	{
		s_isWriting = true;
	}

	~CWritingGuard()
	{
		if (!m_isNested){
			s_isWriting = false;
		}
	}

	bool IsNested() const
	{
		return m_isNested;
	}

private:
	bool m_isNested;
};


QByteArray CutField(const QByteArray& value)
{
	return CSecurityAuditLogComp::SanitizeText(QString::fromUtf8(value), CAuditLogComp::MAX_FIELD_LENGTH).toUtf8();
}


imtbase::ITimeFilterParam::TimeUnit GetTimeUnit(IAuditLog::Period period)
{
	switch (period){
	case IAuditLog::P_HOUR:
		return imtbase::ITimeFilterParam::TU_HOUR;
	case IAuditLog::P_DAY:
		return imtbase::ITimeFilterParam::TU_DAY;
	case IAuditLog::P_WEEK:
		return imtbase::ITimeFilterParam::TU_WEEK;
	case IAuditLog::P_MONTH:
		return imtbase::ITimeFilterParam::TU_MONTH;
	case IAuditLog::P_YEAR:
		return imtbase::ITimeFilterParam::TU_YEAR;
	default:
		return imtbase::ITimeFilterParam::TU_CUSTOM;
	}
}


void CreateQueryFilter(const IAuditLog::Query& query, imtbase::CComplexCollectionFilter& filter)
{
	typedef imtbase::IComplexCollectionFilter Filter;

	Filter::FilterExpression expression;
	expression.fieldFilters << Filter::FieldFilter(AuditMessageFields::s_tenantId, QString::fromUtf8(query.tenantId));
	if (!query.logTypeId.isEmpty()){
		expression.fieldFilters << Filter::FieldFilter(AuditMessageFields::s_logType, QString::fromUtf8(query.logTypeId));
	}

	if (query.minCategory > istd::IInformationProvider::IC_NONE){
		expression.fieldFilters << Filter::FieldFilter(AuditMessageFields::s_category, int(query.minCategory), Filter::FO_NOT_LESS);
	}

	filter.SetFilterExpression(expression);

	// Newest first; the text is looked for in the columns that hold text
	Filter::Fields fields;

	Filter::FieldMetaInfo timeInfo;
	timeInfo.flags = Filter::SO_SORT;
	timeInfo.sortingOrder = Filter::SO_DESC;
	fields << Filter::FieldInfo(AuditMessageFields::s_time, timeInfo);
	fields << Filter::FieldInfo(QByteArrayLiteral("Id"), timeInfo);

	Filter::FieldMetaInfo textInfo;
	textInfo.flags = Filter::SO_TEXT_FILTER;
	fields << Filter::FieldInfo(AuditMessageFields::s_text, textInfo);
	fields << Filter::FieldInfo(AuditMessageFields::s_eventId, textInfo);
	fields << Filter::FieldInfo(AuditMessageFields::s_actorId, textInfo);
	fields << Filter::FieldInfo(AuditMessageFields::s_subjectId, textInfo);

	filter.SetFields(fields);
	filter.SetTextFilter(query.text.trimmed());

	imtbase::CTimeFilterParam timeFilter;
	const imtbase::ITimeFilterParam::TimeUnit timeUnit = GetTimeUnit(query.period);
	if (timeUnit != imtbase::ITimeFilterParam::TU_CUSTOM){
		timeFilter.SetTimeUnit(timeUnit, imtbase::ITimeFilterParam::IM_FOR);
	}
	else{
		const QDateTime begin = query.beginDate.isValid() ? QDateTime(query.beginDate, QTime(0, 0), QTimeZone::utc()) : QDateTime();
		// The end of the range is exclusive: the last day of the query ends at the start of the next one
		const QDateTime end = query.endDate.isValid() ? QDateTime(query.endDate.addDays(1), QTime(0, 0), QTimeZone::utc()) : QDateTime();
		timeFilter.SetTimeRange(imtbase::CTimeRange(begin, end));
	}

	filter.SetTimeFilter(timeFilter);
}


} // anonymous namespace


// public static methods

void CAuditLogComp::PrepareMessage(CAuditMessage& message)
{
	message.SetLogTypeId(CutField(message.GetLogTypeId()));
	message.SetTenantId(CutField(message.GetTenantId()));
	message.SetEventId(CutField(message.GetEventId()));
	message.SetActorId(CutField(message.GetActorId()));
	message.SetSubjectId(CutField(message.GetSubjectId()));
	message.SetProductId(CutField(message.GetProductId()));
	message.SetText(CSecurityAuditLogComp::SanitizeText(message.GetInformationDescription(), MAX_TEXT_LENGTH));
	message.SetSource(CSecurityAuditLogComp::SanitizeText(message.GetInformationSource(), MAX_FIELD_LENGTH));

	QDateTime timeStamp = message.GetInformationTimeStamp();
	message.SetTimeStamp(timeStamp.isValid() ? timeStamp.toUTC() : QDateTime::currentDateTimeUtc());
}


// reimplemented (imtauth::IAuditLog)

bool CAuditLogComp::AddAuditMessage(const IAuditMessage& message)
{
	if (!IsEnabled() || !m_messageCollectionCompPtr.IsValid() || !IsStored(message.GetTenantId())){
		return false;
	}

	CWritingGuard guard;
	if (guard.IsNested()){
		return false;
	}

	CAuditMessage storedMessage;
	if (!storedMessage.CopyFrom(message)){
		return false;
	}

	if (storedMessage.GetLogTypeId().isEmpty()){
		storedMessage.SetLogTypeId(*m_defaultLogTypeAttrPtr);
	}

	PrepareMessage(storedMessage);

	const QByteArray messageId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	const QByteArray insertedId = m_messageCollectionCompPtr->InsertNewObject(
				CAuditMessage::GetMessageTypeId(),
				QString(),
				QString(),
				&storedMessage,
				messageId);
	if (insertedId.isEmpty()){
		// Reported once until a write succeeds: the report may come back to this log as a message of a logger
		if (!m_isWriteErrorReported.exchange(true)){
			SendErrorMessage(0, QStringLiteral("A message of the audit log '%1' could not be written").arg(QString::fromUtf8(storedMessage.GetLogTypeId())), "CAuditLogComp");
		}

		return false;
	}

	m_isWriteErrorReported = false;

	return true;
}


bool CAuditLogComp::GetAuditMessages(
			const Query& query,
			int offset,
			int count,
			AuditMessages& messages,
			int* totalCountPtr) const
{
	messages.clear();
	if (totalCountPtr != nullptr){
		*totalCountPtr = 0;
	}

	if (!m_messageCollectionCompPtr.IsValid()){
		return false;
	}

	imtbase::CComplexCollectionFilter complexFilter;
	CreateQueryFilter(query, complexFilter);

	iprm::CParamsSet filterParams;
	filterParams.SetEditableParameter("ComplexFilter", &complexFilter);

	// Iterators treat a zero count as unlimited. For a count-only read request the smallest page.
	const int pageSize = count == 0 ? 1 : count;
	istd::TDelPtr<imtbase::IObjectCollectionIterator> iteratorPtr(
				m_messageCollectionCompPtr->CreateObjectCollectionIterator(QByteArray(), qMax(0, offset), pageSize, &filterParams));
	if (!iteratorPtr.IsValid() || iteratorPtr->GetElementsCount() < 0){
		return false;
	}

	if (totalCountPtr != nullptr){
		*totalCountPtr = iteratorPtr->GetElementsCount();
	}

	if (count == 0){
		return true;
	}

	// A message that cannot be loaded is left out and reported: a message is never deleted, so failing the whole page for
	// it would leave the page unreadable for good
	int unreadCount = 0;
	while ((count < 0 || messages.size() < count) && iteratorPtr->Next()){
		imtbase::IObjectCollection::DataPtr dataPtr;
		const IAuditMessage* storedMessagePtr = nullptr;
		if (iteratorPtr->GetObjectData(dataPtr)){
			storedMessagePtr = dynamic_cast<const IAuditMessage*>(dataPtr.GetPtr());
		}

		if (storedMessagePtr == nullptr){
			++unreadCount;

			continue;
		}

		// The collection does not know the filter when it selects every element: the loaded message is checked as well
		if (		storedMessagePtr->GetTenantId() != query.tenantId
					|| (!query.logTypeId.isEmpty() && storedMessagePtr->GetLogTypeId() != query.logTypeId)){
			continue;
		}

		CAuditMessage* messagePtr = new CAuditMessage;
		AuditMessagePtr sharedMessagePtr(messagePtr);
		if (messagePtr->CopyFrom(*storedMessagePtr)){
			messages.append(sharedMessagePtr);
		}
		else{
			++unreadCount;
		}
	}

	if (unreadCount > 0){
		SendWarningMessage(0, QStringLiteral("%1 message(s) of the audit log could not be read and are left out").arg(unreadCount), "CAuditLogComp");
	}

	return true;
}


// reimplemented (ilog::IMessageConsumer)

bool CAuditLogComp::IsMessageSupported(int messageCategory, int /*messageId*/, const istd::IInformationProvider* messagePtr) const
{
	if (!IsEnabled() || s_isWriting){
		return false;
	}

	const IAuditMessage* auditMessagePtr = dynamic_cast<const IAuditMessage*>(messagePtr);
	if (auditMessagePtr != nullptr){
		return IsStored(auditMessagePtr->GetTenantId());
	}

	// Any other message is a message of the server
	if (!IsStored(QByteArray())){
		return false;
	}

	return (messageCategory < 0) || (messageCategory >= *m_minConsumedCategoryAttrPtr);
}


void CAuditLogComp::AddMessage(const MessagePtr& messagePtr)
{
	if (!messagePtr.IsValid()){
		return;
	}

	const IAuditMessage* auditMessagePtr = dynamic_cast<const IAuditMessage*>(messagePtr.GetPtr());
	if (auditMessagePtr != nullptr){
		AddAuditMessage(*auditMessagePtr);

		return;
	}

	if (!IsStored(QByteArray()) || messagePtr->GetInformationCategory() < *m_minConsumedCategoryAttrPtr){
		return;
	}

	CAuditMessage message;
	message.SetMessageValues(
				messagePtr->GetInformationCategory(),
				messagePtr->GetInformationId(),
				messagePtr->GetInformationDescription(),
				messagePtr->GetInformationSource(),
				messagePtr->GetInformationFlags());
	message.SetTimeStamp(messagePtr->GetInformationTimeStamp());
	message.SetLogTypeId(*m_defaultLogTypeAttrPtr);

	AddAuditMessage(message);
}


// private methods

bool CAuditLogComp::IsEnabled() const
{
	return !m_enabledParamCompPtr.IsValid() || m_enabledParamCompPtr->IsEnabled();
}


bool CAuditLogComp::IsStored(const QByteArray& tenantId) const
{
	return !tenantId.isEmpty() || *m_storeServerMessagesAttrPtr;
}


} // namespace imtauth


