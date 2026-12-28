// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdesk/CSupportTicketComp.h>


// STL includes
#include <limits>

// ACF includes
#include <istd/CChangeNotifier.h>
#include <iser/IArchive.h>
#include <iser/CArchiveTag.h>
#include <iser/CPrimitiveTypesSerializer.h>

// ImtCore includes
#include <imtcore/Version.h>


namespace imtdesk
{


// reimplemented (imtdesk::ISupportTicket)

QByteArray CSupportTicketComp::GetId() const
{
	return m_id;
}


void CSupportTicketComp::SetId(const QByteArray& id)
{
	if (m_id != id){
		istd::CChangeNotifier notifier(this);

		m_id = id;
	}
}


QString CSupportTicketComp::GetTitle() const
{
	return m_title;
}


void CSupportTicketComp::SetTitle(const QString& title)
{
	if (m_title != title){
		istd::CChangeNotifier notifier(this);

		m_title = title;
	}
}


QString CSupportTicketComp::GetDescription() const
{
	return m_description;
}


void CSupportTicketComp::SetDescription(const QString& description)
{
	if (m_description != description){
		istd::CChangeNotifier notifier(this);

		m_description = description;
	}
}


ISupportTicket::TicketType CSupportTicketComp::GetTicketType() const
{
	return m_ticketType;
}


void CSupportTicketComp::SetTicketType(TicketType ticketType)
{
	if (m_ticketType != ticketType){
		istd::CChangeNotifier notifier(this);

		m_ticketType = ticketType;
	}
}


ISupportTicket::TicketStatus CSupportTicketComp::GetStatus() const
{
	return m_status;
}


void CSupportTicketComp::SetStatus(TicketStatus status)
{
	if (m_status != status){
		istd::CChangeNotifier notifier(this);

		m_status = status;
	}
}


ISupportTicket::StateReason CSupportTicketComp::GetStateReason() const
{
	return m_stateReason;
}


void CSupportTicketComp::SetStateReason(StateReason stateReason)
{
	if (m_stateReason != stateReason){
		istd::CChangeNotifier notifier(this);

		m_stateReason = stateReason;
	}
}


ISupportTicket::TicketPriority CSupportTicketComp::GetPriority() const
{
	return m_priority;
}


void CSupportTicketComp::SetPriority(TicketPriority priority)
{
	if (m_priority != priority){
		istd::CChangeNotifier notifier(this);

		m_priority = priority;
	}
}


QByteArrayList CSupportTicketComp::GetAssigneeIds() const
{
	return m_assigneeIds;
}


void CSupportTicketComp::SetAssigneeIds(const QByteArrayList& assigneeIds)
{
	if (m_assigneeIds != assigneeIds){
		istd::CChangeNotifier notifier(this);

		m_assigneeIds = assigneeIds;
	}
}


QByteArray CSupportTicketComp::GetReporterId() const
{
	return m_reporterId;
}


void CSupportTicketComp::SetReporterId(const QByteArray& reporterId)
{
	if (m_reporterId != reporterId){
		istd::CChangeNotifier notifier(this);

		m_reporterId = reporterId;
	}
}


QByteArray CSupportTicketComp::GetConversationId() const
{
	return m_conversationId;
}


void CSupportTicketComp::SetConversationId(const QByteArray& conversationId)
{
	if (m_conversationId != conversationId){
		istd::CChangeNotifier notifier(this);

		m_conversationId = conversationId;
	}
}


QByteArray CSupportTicketComp::GetMessageId() const
{
	return m_messageId;
}


void CSupportTicketComp::SetMessageId(const QByteArray& messageId)
{
	if (m_messageId != messageId){
		istd::CChangeNotifier notifier(this);

		m_messageId = messageId;
	}
}


QStringList CSupportTicketComp::GetTags() const
{
	return m_tags;
}


void CSupportTicketComp::SetTags(const QStringList& tags)
{
	if (m_tags != tags){
		istd::CChangeNotifier notifier(this);

		m_tags = tags;
	}
}


QByteArrayList CSupportTicketComp::GetLabelIds() const
{
	return m_labelIds;
}


void CSupportTicketComp::SetLabelIds(const QByteArrayList& labelIds)
{
	if (m_labelIds != labelIds){
		istd::CChangeNotifier notifier(this);

		m_labelIds = labelIds;
	}
}


bool CSupportTicketComp::IsLocked() const
{
	return m_locked;
}


void CSupportTicketComp::SetLocked(bool locked)
{
	if (m_locked != locked){
		istd::CChangeNotifier notifier(this);

		m_locked = locked;
	}
}


QString CSupportTicketComp::GetLockReason() const
{
	return m_lockReason;
}


void CSupportTicketComp::SetLockReason(const QString& lockReason)
{
	if (m_lockReason != lockReason){
		istd::CChangeNotifier notifier(this);

		m_lockReason = lockReason;
	}
}


int CSupportTicketComp::GetNumber() const
{
	return m_number;
}


void CSupportTicketComp::SetNumber(int number)
{
	if (m_number != number){
		istd::CChangeNotifier notifier(this);

		m_number = number;
	}
}


QString CSupportTicketComp::GetCreatedAt() const
{
	return m_createdAt;
}


void CSupportTicketComp::SetCreatedAt(const QString& createdAt)
{
	if (m_createdAt != createdAt){
		istd::CChangeNotifier notifier(this);

		m_createdAt = createdAt;
	}
}


QString CSupportTicketComp::GetUpdatedAt() const
{
	return m_updatedAt;
}


void CSupportTicketComp::SetUpdatedAt(const QString& updatedAt)
{
	if (m_updatedAt != updatedAt){
		istd::CChangeNotifier notifier(this);

		m_updatedAt = updatedAt;
	}
}


QString CSupportTicketComp::GetClosedAt() const
{
	return m_closedAt;
}


void CSupportTicketComp::SetClosedAt(const QString& closedAt)
{
	if (m_closedAt != closedAt){
		istd::CChangeNotifier notifier(this);

		m_closedAt = closedAt;
	}
}


QString CSupportTicketComp::GetResolvedAt() const
{
	return m_resolvedAt;
}


void CSupportTicketComp::SetResolvedAt(const QString& resolvedAt)
{
	if (m_resolvedAt != resolvedAt){
		istd::CChangeNotifier notifier(this);

		m_resolvedAt = resolvedAt;
	}
}


QByteArrayList CSupportTicketComp::GetEntityReferences() const
{
	return m_entityReferences;
}


void CSupportTicketComp::SetEntityReferences(const QByteArrayList& entityReferences)
{
	if (m_entityReferences != entityReferences){
		istd::CChangeNotifier notifier(this);

		m_entityReferences = entityReferences;
	}
}


ISupportTicket::WorkflowStatus CSupportTicketComp::GetWorkflowStatus() const
{
	return m_workflowStatus;
}


void CSupportTicketComp::SetWorkflowStatus(WorkflowStatus workflowStatus)
{
	if (m_workflowStatus != workflowStatus){
		istd::CChangeNotifier notifier(this);

		m_workflowStatus = workflowStatus;
	}
}


QString CSupportTicketComp::GetStartDate() const
{
	return m_startDate;
}


void CSupportTicketComp::SetStartDate(const QString& startDate)
{
	if (m_startDate != startDate){
		istd::CChangeNotifier notifier(this);

		m_startDate = startDate;
	}
}


QString CSupportTicketComp::GetDueDate() const
{
	return m_dueDate;
}


void CSupportTicketComp::SetDueDate(const QString& dueDate)
{
	if (m_dueDate != dueDate){
		istd::CChangeNotifier notifier(this);

		m_dueDate = dueDate;
	}
}


int CSupportTicketComp::GetPlannedEffort() const
{
	return m_plannedEffort;
}


void CSupportTicketComp::SetPlannedEffort(int minutes)
{
	if (m_plannedEffort != minutes){
		istd::CChangeNotifier notifier(this);

		m_plannedEffort = minutes;
	}
}


ISupportTicket::SourceKind CSupportTicketComp::GetSourceKind() const
{
	return m_sourceKind;
}


void CSupportTicketComp::SetSourceKind(SourceKind sourceKind)
{
	if (m_sourceKind != sourceKind){
		istd::CChangeNotifier notifier(this);

		m_sourceKind = sourceKind;
	}
}


QByteArray CSupportTicketComp::GetConnectorId() const
{
	return m_connectorId;
}


void CSupportTicketComp::SetConnectorId(const QByteArray& connectorId)
{
	if (m_connectorId != connectorId){
		istd::CChangeNotifier notifier(this);

		m_connectorId = connectorId;
	}
}


QByteArray CSupportTicketComp::GetProjectId() const
{
	return m_projectId;
}


void CSupportTicketComp::SetProjectId(const QByteArray& projectId)
{
	if (m_projectId != projectId){
		istd::CChangeNotifier notifier(this);

		m_projectId = projectId;
	}
}


QByteArray CSupportTicketComp::GetInstalledProductId() const
{
	return m_installedProductId;
}


void CSupportTicketComp::SetInstalledProductId(const QByteArray& installedProductId)
{
	if (m_installedProductId != installedProductId){
		istd::CChangeNotifier notifier(this);

		m_installedProductId = installedProductId;
	}
}


// reimplemented (iser::ISerializable)

bool CSupportTicketComp::Serialize(iser::IArchive& archive)
{
	istd::CChangeNotifier notifier(archive.IsStoring() ? nullptr : this);

	// An archive without versions is a copy inside of the program and has all the fields
	quint32 imtCoreVersion;
	if (!archive.GetVersionInfo().GetVersionNumber(imtcore::VI_IMTCORE, imtCoreVersion)){
		imtCoreVersion = std::numeric_limits<quint32>::max();
	}

	bool retVal = true;

	iser::CArchiveTag idTag("Id", "Id", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(idTag);
	retVal = retVal && archive.Process(m_id);
	retVal = retVal && archive.EndTag(idTag);

	iser::CArchiveTag titleTag("Title", "Title", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(titleTag);
	retVal = retVal && archive.Process(m_title);
	retVal = retVal && archive.EndTag(titleTag);

	iser::CArchiveTag descriptionTag("Description", "Description", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(descriptionTag);
	retVal = retVal && archive.Process(m_description);
	retVal = retVal && archive.EndTag(descriptionTag);

	iser::CArchiveTag ticketTypeTag("TicketType", "Ticket type", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(ticketTypeTag);
	retVal = retVal && I_SERIALIZE_ENUM(TicketType, archive, m_ticketType);
	retVal = retVal && archive.EndTag(ticketTypeTag);

	iser::CArchiveTag statusTag("Status", "Status", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(statusTag);
	retVal = retVal && I_SERIALIZE_ENUM(TicketStatus, archive, m_status);
	retVal = retVal && archive.EndTag(statusTag);

	iser::CArchiveTag stateReasonTag("StateReason", "State reason", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(stateReasonTag);
	retVal = retVal && I_SERIALIZE_ENUM(StateReason, archive, m_stateReason);
	retVal = retVal && archive.EndTag(stateReasonTag);

	iser::CArchiveTag priorityTag("Priority", "Priority", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(priorityTag);
	retVal = retVal && I_SERIALIZE_ENUM(TicketPriority, archive, m_priority);
	retVal = retVal && archive.EndTag(priorityTag);

	retVal = retVal && iser::CPrimitiveTypesSerializer::SerializeContainer<QByteArrayList>(archive, m_assigneeIds, "AssigneeIds", "AssigneeId");

	iser::CArchiveTag reporterIdTag("ReporterId", "Reporter ID", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(reporterIdTag);
	retVal = retVal && archive.Process(m_reporterId);
	retVal = retVal && archive.EndTag(reporterIdTag);

	iser::CArchiveTag conversationIdTag("ConversationId", "Conversation ID", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(conversationIdTag);
	retVal = retVal && archive.Process(m_conversationId);
	retVal = retVal && archive.EndTag(conversationIdTag);

	iser::CArchiveTag messageIdTag("MessageId", "Message ID", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(messageIdTag);
	retVal = retVal && archive.Process(m_messageId);
	retVal = retVal && archive.EndTag(messageIdTag);

	retVal = retVal && iser::CPrimitiveTypesSerializer::SerializeContainer<QStringList>(archive, m_tags, "Tags", "Tag");

	retVal = retVal && iser::CPrimitiveTypesSerializer::SerializeContainer<QByteArrayList>(archive, m_labelIds, "LabelIds", "LabelId");

	iser::CArchiveTag lockedTag("Locked", "Locked", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(lockedTag);
	retVal = retVal && archive.Process(m_locked);
	retVal = retVal && archive.EndTag(lockedTag);

	iser::CArchiveTag lockReasonTag("LockReason", "Lock reason", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(lockReasonTag);
	retVal = retVal && archive.Process(m_lockReason);
	retVal = retVal && archive.EndTag(lockReasonTag);

	iser::CArchiveTag numberTag("Number", "Number", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(numberTag);
	retVal = retVal && archive.Process(m_number);
	retVal = retVal && archive.EndTag(numberTag);

	iser::CArchiveTag createdAtTag("CreatedAt", "Created at", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(createdAtTag);
	retVal = retVal && archive.Process(m_createdAt);
	retVal = retVal && archive.EndTag(createdAtTag);

	iser::CArchiveTag updatedAtTag("UpdatedAt", "Updated at", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(updatedAtTag);
	retVal = retVal && archive.Process(m_updatedAt);
	retVal = retVal && archive.EndTag(updatedAtTag);

	iser::CArchiveTag closedAtTag("ClosedAt", "Closed at", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(closedAtTag);
	retVal = retVal && archive.Process(m_closedAt);
	retVal = retVal && archive.EndTag(closedAtTag);

	iser::CArchiveTag resolvedAtTag("ResolvedAt", "Resolved at", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(resolvedAtTag);
	retVal = retVal && archive.Process(m_resolvedAt);
	retVal = retVal && archive.EndTag(resolvedAtTag);

	retVal = retVal && iser::CPrimitiveTypesSerializer::SerializeContainer<QByteArrayList>(archive, m_entityReferences, "EntityReferences", "EntityReferenceId");

	if (imtCoreVersion >= 24344){
		iser::CArchiveTag workflowStatusTag("WorkflowStatus", "Workflow status", iser::CArchiveTag::TT_LEAF);
		retVal = retVal && archive.BeginTag(workflowStatusTag);
		retVal = retVal && I_SERIALIZE_ENUM(WorkflowStatus, archive, m_workflowStatus);
		retVal = retVal && archive.EndTag(workflowStatusTag);

		iser::CArchiveTag startDateTag("StartDate", "Start date", iser::CArchiveTag::TT_LEAF);
		retVal = retVal && archive.BeginTag(startDateTag);
		retVal = retVal && archive.Process(m_startDate);
		retVal = retVal && archive.EndTag(startDateTag);

		iser::CArchiveTag dueDateTag("DueDate", "Due date", iser::CArchiveTag::TT_LEAF);
		retVal = retVal && archive.BeginTag(dueDateTag);
		retVal = retVal && archive.Process(m_dueDate);
		retVal = retVal && archive.EndTag(dueDateTag);

		iser::CArchiveTag plannedEffortTag("PlannedEffort", "Planned effort", iser::CArchiveTag::TT_LEAF);
		retVal = retVal && archive.BeginTag(plannedEffortTag);
		retVal = retVal && archive.Process(m_plannedEffort);
		retVal = retVal && archive.EndTag(plannedEffortTag);

		iser::CArchiveTag sourceKindTag("SourceKind", "Source kind", iser::CArchiveTag::TT_LEAF);
		retVal = retVal && archive.BeginTag(sourceKindTag);
		retVal = retVal && I_SERIALIZE_ENUM(SourceKind, archive, m_sourceKind);
		retVal = retVal && archive.EndTag(sourceKindTag);

		iser::CArchiveTag connectorIdTag("ConnectorId", "Connector ID", iser::CArchiveTag::TT_LEAF);
		retVal = retVal && archive.BeginTag(connectorIdTag);
		retVal = retVal && archive.Process(m_connectorId);
		retVal = retVal && archive.EndTag(connectorIdTag);

		iser::CArchiveTag projectIdTag("ProjectId", "Project ID", iser::CArchiveTag::TT_LEAF);
		retVal = retVal && archive.BeginTag(projectIdTag);
		retVal = retVal && archive.Process(m_projectId);
		retVal = retVal && archive.EndTag(projectIdTag);

		iser::CArchiveTag installedProductIdTag("InstalledProductId", "Installed product ID", iser::CArchiveTag::TT_LEAF);
		retVal = retVal && archive.BeginTag(installedProductIdTag);
		retVal = retVal && archive.Process(m_installedProductId);
		retVal = retVal && archive.EndTag(installedProductIdTag);
	}
	else if (!archive.IsStoring()){
		// As the server derives it for the stored tickets
		m_workflowStatus = (m_status == TS_CLOSED)
					? ((m_stateReason == SR_NOT_PLANNED) ? WS_REJECTED : WS_CLOSED)
					: (m_assigneeIds.isEmpty() ? WS_NEW : WS_ASSIGNED);
		m_startDate.clear();
		m_dueDate.clear();
		m_plannedEffort = 0;
		m_sourceKind = SK_INTERNAL;
		m_connectorId.clear();
		m_projectId.clear();
		m_installedProductId.clear();
	}

	return retVal;
}


// reimplemented (istd::IChangeable)

int CSupportTicketComp::GetSupportedOperations() const
{
	return SO_COPY | SO_CLONE | SO_COMPARE | SO_RESET;
}


bool CSupportTicketComp::CopyFrom(const IChangeable& object, CompatibilityMode /*mode*/)
{
	const ISupportTicket* srcPtr = dynamic_cast<const ISupportTicket*>(&object);
	if (srcPtr == nullptr){
		return false;
	}

	istd::CChangeNotifier notifier(this);

	m_id = srcPtr->GetId();
	m_title = srcPtr->GetTitle();
	m_description = srcPtr->GetDescription();
	m_ticketType = srcPtr->GetTicketType();
	m_status = srcPtr->GetStatus();
	m_stateReason = srcPtr->GetStateReason();
	m_priority = srcPtr->GetPriority();
	m_assigneeIds = srcPtr->GetAssigneeIds();
	m_reporterId = srcPtr->GetReporterId();
	m_conversationId = srcPtr->GetConversationId();
	m_messageId = srcPtr->GetMessageId();
	m_tags = srcPtr->GetTags();
	m_labelIds = srcPtr->GetLabelIds();
	m_locked = srcPtr->IsLocked();
	m_lockReason = srcPtr->GetLockReason();
	m_number = srcPtr->GetNumber();
	m_createdAt = srcPtr->GetCreatedAt();
	m_updatedAt = srcPtr->GetUpdatedAt();
	m_closedAt = srcPtr->GetClosedAt();
	m_resolvedAt = srcPtr->GetResolvedAt();
	m_entityReferences = srcPtr->GetEntityReferences();
	m_workflowStatus = srcPtr->GetWorkflowStatus();
	m_startDate = srcPtr->GetStartDate();
	m_dueDate = srcPtr->GetDueDate();
	m_plannedEffort = srcPtr->GetPlannedEffort();
	m_sourceKind = srcPtr->GetSourceKind();
	m_connectorId = srcPtr->GetConnectorId();
	m_projectId = srcPtr->GetProjectId();
	m_installedProductId = srcPtr->GetInstalledProductId();

	return true;
}


bool CSupportTicketComp::IsEqual(const IChangeable& object) const
{
	const ISupportTicket* srcPtr = dynamic_cast<const ISupportTicket*>(&object);
	if (srcPtr == nullptr){
		return false;
	}

	bool result = m_id == srcPtr->GetId()
		&& m_title == srcPtr->GetTitle()
		&& m_description == srcPtr->GetDescription()
		&& m_ticketType == srcPtr->GetTicketType()
		&& m_status == srcPtr->GetStatus()
		&& m_stateReason == srcPtr->GetStateReason()
		&& m_priority == srcPtr->GetPriority()
		&& m_assigneeIds == srcPtr->GetAssigneeIds()
		&& m_reporterId == srcPtr->GetReporterId()
		&& m_conversationId == srcPtr->GetConversationId()
		&& m_messageId == srcPtr->GetMessageId()
		&& m_tags == srcPtr->GetTags()
		&& m_labelIds == srcPtr->GetLabelIds()
		&& m_locked == srcPtr->IsLocked()
		&& m_lockReason == srcPtr->GetLockReason()
		&& m_number == srcPtr->GetNumber()
		&& m_createdAt == srcPtr->GetCreatedAt()
		&& m_updatedAt == srcPtr->GetUpdatedAt()
		&& m_closedAt == srcPtr->GetClosedAt()
		&& m_resolvedAt == srcPtr->GetResolvedAt()
		&& m_entityReferences == srcPtr->GetEntityReferences()
		&& m_workflowStatus == srcPtr->GetWorkflowStatus()
		&& m_startDate == srcPtr->GetStartDate()
		&& m_dueDate == srcPtr->GetDueDate()
		&& m_plannedEffort == srcPtr->GetPlannedEffort()
		&& m_sourceKind == srcPtr->GetSourceKind()
		&& m_connectorId == srcPtr->GetConnectorId()
		&& m_projectId == srcPtr->GetProjectId()
		&& m_installedProductId == srcPtr->GetInstalledProductId();

	return result;
}


istd::IChangeableUniquePtr CSupportTicketComp::CloneMe(CompatibilityMode mode) const
{
	istd::TUniqueInterfacePtr<CSupportTicketComp> clonePtr(new CSupportTicketComp());
	if (clonePtr->CopyFrom(*this, mode)){
		return clonePtr;
	}

	return nullptr;
}


bool CSupportTicketComp::ResetData(CompatibilityMode /*mode*/)
{
	istd::CChangeNotifier notifier(this);

	m_id.clear();
	m_title.clear();
	m_description.clear();
	m_ticketType = TT_SUPPORT_REQUEST;
	m_status = TS_OPEN;
	m_stateReason = SR_NONE;
	m_priority = TP_MEDIUM;
	m_assigneeIds.clear();
	m_reporterId.clear();
	m_conversationId.clear();
	m_messageId.clear();
	m_tags.clear();
	m_labelIds.clear();
	m_locked = false;
	m_lockReason.clear();
	m_number = 0;
	m_createdAt.clear();
	m_updatedAt.clear();
	m_closedAt.clear();
	m_resolvedAt.clear();
	m_entityReferences.clear();
	m_workflowStatus = WS_NEW;
	m_startDate.clear();
	m_dueDate.clear();
	m_plannedEffort = 0;
	m_sourceKind = SK_INTERNAL;
	m_connectorId.clear();
	m_projectId.clear();
	m_installedProductId.clear();

	return true;
}


} // namespace imtdesk
