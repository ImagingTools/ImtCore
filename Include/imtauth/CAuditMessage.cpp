// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CAuditMessage.h>


// ACF includes
#include <iser/CArchiveTag.h>
#include <iser/IArchive.h>
#include <istd/CChangeNotifier.h>


namespace imtauth
{


namespace
{


template <typename Value>
void AssignValue(istd::IChangeable& object, Value& member, const Value& value)
{
	if (member != value){
		istd::CChangeNotifier notifier(&object);

		member = value;
	}
}


bool SerializeLeaf(iser::IArchive& archive, const char* id, const char* description, QByteArray& value)
{
	iser::CArchiveTag tag(id, description, iser::CArchiveTag::TT_LEAF);

	bool retVal = archive.BeginTag(tag);
	retVal = retVal && archive.Process(value);
	retVal = retVal && archive.EndTag(tag);

	return retVal;
}


} // anonymous namespace


// public methods

CAuditMessage::CAuditMessage()
	:m_isFailure(false)
{
	m_category = IC_INFO;
	m_id = 0;
	m_timeStamp = QDateTime::currentDateTimeUtc();
}


CAuditMessage::CAuditMessage(
			const QByteArray& logTypeId,
			istd::IInformationProvider::InformationCategory category,
			const QByteArray& eventId,
			const QString& text,
			const QString& source,
			const QDateTime* timeStampPtr)
	:BaseClass(category, 0, text, source, 0, timeStampPtr),
	m_logTypeId(logTypeId),
	m_eventId(eventId),
	m_isFailure(false)
{
	if (timeStampPtr == nullptr){
		m_timeStamp = QDateTime::currentDateTimeUtc();
	}
}


void CAuditMessage::SetLogTypeId(const QByteArray& logTypeId)
{
	AssignValue(*this, m_logTypeId, logTypeId);
}


void CAuditMessage::SetTenantId(const QByteArray& tenantId)
{
	AssignValue(*this, m_tenantId, tenantId);
}


void CAuditMessage::SetEventId(const QByteArray& eventId)
{
	AssignValue(*this, m_eventId, eventId);
}


void CAuditMessage::SetActorId(const QByteArray& actorId)
{
	AssignValue(*this, m_actorId, actorId);
}


void CAuditMessage::SetSubjectId(const QByteArray& subjectId)
{
	AssignValue(*this, m_subjectId, subjectId);
}


void CAuditMessage::SetProductId(const QByteArray& productId)
{
	AssignValue(*this, m_productId, productId);
}


void CAuditMessage::SetFailure(bool isFailure)
{
	AssignValue(*this, m_isFailure, isFailure);
}


void CAuditMessage::SetTimeStamp(const QDateTime& timeStamp)
{
	AssignValue(*this, m_timeStamp, timeStamp);
}


// reimplemented (imtauth::IAuditMessage)

QByteArray CAuditMessage::GetLogTypeId() const
{
	return m_logTypeId;
}


QByteArray CAuditMessage::GetTenantId() const
{
	return m_tenantId;
}


QByteArray CAuditMessage::GetEventId() const
{
	return m_eventId;
}


QByteArray CAuditMessage::GetActorId() const
{
	return m_actorId;
}


QByteArray CAuditMessage::GetSubjectId() const
{
	return m_subjectId;
}


QByteArray CAuditMessage::GetProductId() const
{
	return m_productId;
}


bool CAuditMessage::IsFailure() const
{
	return m_isFailure;
}


// reimplemented (iser::IObject)

QByteArray CAuditMessage::GetFactoryId() const
{
	return GetMessageTypeId();
}


// reimplemented (iser::ISerializable)

bool CAuditMessage::Serialize(iser::IArchive& archive)
{
	istd::CChangeNotifier notifier(archive.IsStoring() ? nullptr : this, &GetAllChanges());

	bool retVal = BaseClass::Serialize(archive);

	retVal = retVal && SerializeLeaf(archive, "LogType", "Type of the audit log", m_logTypeId);
	retVal = retVal && SerializeLeaf(archive, "TenantId", "Organization of the message", m_tenantId);
	retVal = retVal && SerializeLeaf(archive, "EventId", "Kind of the event", m_eventId);
	retVal = retVal && SerializeLeaf(archive, "ActorId", "Who acted", m_actorId);
	retVal = retVal && SerializeLeaf(archive, "SubjectId", "What the event is about", m_subjectId);
	retVal = retVal && SerializeLeaf(archive, "ProductId", "Product of the request", m_productId);

	iser::CArchiveTag failureTag("IsFailure", "The operation failed", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(failureTag);
	retVal = retVal && archive.Process(m_isFailure);
	retVal = retVal && archive.EndTag(failureTag);

	return retVal;
}


// reimplemented (istd::IChangeable)

bool CAuditMessage::CopyFrom(const istd::IChangeable& object, CompatibilityMode mode)
{
	istd::CChangeNotifier notifier(this);

	if (!BaseClass::CopyFrom(object, mode)){
		return false;
	}

	const IAuditMessage* auditMessagePtr = dynamic_cast<const IAuditMessage*>(&object);
	if (auditMessagePtr != nullptr){
		m_logTypeId = auditMessagePtr->GetLogTypeId();
		m_tenantId = auditMessagePtr->GetTenantId();
		m_eventId = auditMessagePtr->GetEventId();
		m_actorId = auditMessagePtr->GetActorId();
		m_subjectId = auditMessagePtr->GetSubjectId();
		m_productId = auditMessagePtr->GetProductId();
		m_isFailure = auditMessagePtr->IsFailure();
	}

	return true;
}


bool CAuditMessage::IsEqual(const istd::IChangeable& object) const
{
	const CAuditMessage* otherPtr = dynamic_cast<const CAuditMessage*>(&object);
	if (otherPtr == nullptr){
		return false;
	}

	return		m_category == otherPtr->m_category
			&&	m_id == otherPtr->m_id
			&&	m_text == otherPtr->m_text
			&&	m_source == otherPtr->m_source
			&&	m_flags == otherPtr->m_flags
			&&	m_timeStamp == otherPtr->m_timeStamp
			&&	m_logTypeId == otherPtr->m_logTypeId
			&&	m_tenantId == otherPtr->m_tenantId
			&&	m_eventId == otherPtr->m_eventId
			&&	m_actorId == otherPtr->m_actorId
			&&	m_subjectId == otherPtr->m_subjectId
			&&	m_productId == otherPtr->m_productId
			&&	m_isFailure == otherPtr->m_isFailure;
}


istd::IChangeableUniquePtr CAuditMessage::CloneMe(CompatibilityMode mode) const
{
	istd::IChangeableUniquePtr clonePtr(new CAuditMessage);
	if (!clonePtr->CopyFrom(*this, mode)){
		return istd::IChangeableUniquePtr();
	}

	return clonePtr;
}


// public static methods

QByteArray CAuditMessage::GetMessageTypeId()
{
	return QByteArrayLiteral("AuditMessage");
}


} // namespace imtauth


