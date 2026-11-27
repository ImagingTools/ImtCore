// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdesk/CTaskComp.h>


// STL includes
#include <algorithm>

// ACF includes
#include <istd/CChangeNotifier.h>
#include <iser/IArchive.h>
#include <iser/CArchiveTag.h>
#include <iser/CPrimitiveTypesSerializer.h>


namespace imtdesk
{


namespace
{


template <typename Value>
bool SerializeLeaf(iser::IArchive& archive, const QByteArray& id, const QByteArray& description, Value& value)
{
	iser::CArchiveTag tag(id, description, iser::CArchiveTag::TT_LEAF);
	bool retVal = archive.BeginTag(tag);
	retVal = retVal && archive.Process(value);
	retVal = retVal && archive.EndTag(tag);

	return retVal;
}


} // namespace


// reimplemented (imtdesk::ITask)

QByteArray CTaskComp::GetId() const
{
	return m_id;
}


void CTaskComp::SetId(const QByteArray& id)
{
	SetValue(m_id, id);
}


int CTaskComp::GetNumber() const
{
	return m_number;
}


void CTaskComp::SetNumber(int number)
{
	SetValue(m_number, number);
}


QString CTaskComp::GetTitle() const
{
	return m_title;
}


void CTaskComp::SetTitle(const QString& title)
{
	SetValue(m_title, title);
}


QString CTaskComp::GetDescription() const
{
	return m_description;
}


void CTaskComp::SetDescription(const QString& description)
{
	SetValue(m_description, description);
}


QByteArray CTaskComp::GetTicketId() const
{
	return m_ticketId;
}


void CTaskComp::SetTicketId(const QByteArray& ticketId)
{
	SetValue(m_ticketId, ticketId);
}


QByteArray CTaskComp::GetProjectId() const
{
	return m_projectId;
}


void CTaskComp::SetProjectId(const QByteArray& projectId)
{
	SetValue(m_projectId, projectId);
}


QByteArray CTaskComp::GetAssigneeId() const
{
	return m_assigneeId;
}


void CTaskComp::SetAssigneeId(const QByteArray& assigneeId)
{
	SetValue(m_assigneeId, assigneeId);
}


QByteArrayList CTaskComp::GetWatcherIds() const
{
	return m_watcherIds;
}


void CTaskComp::SetWatcherIds(const QByteArrayList& watcherIds)
{
	// Watchers are a set: each user once, sorted, so that a stored and reloaded task compares equal.
	QByteArrayList uniqueIds;
	for (const QByteArray& watcherId : watcherIds){
		if (!watcherId.isEmpty() && !uniqueIds.contains(watcherId)){
			uniqueIds << watcherId;
		}
	}
	std::sort(uniqueIds.begin(), uniqueIds.end());

	SetValue(m_watcherIds, uniqueIds);
}


QByteArray CTaskComp::GetCreatorId() const
{
	return m_creatorId;
}


void CTaskComp::SetCreatorId(const QByteArray& creatorId)
{
	SetValue(m_creatorId, creatorId);
}


ITask::TaskStatus CTaskComp::GetStatus() const
{
	return m_status;
}


void CTaskComp::SetStatus(TaskStatus status)
{
	SetValue(m_status, status);
}


ITask::TaskPriority CTaskComp::GetPriority() const
{
	return m_priority;
}


void CTaskComp::SetPriority(TaskPriority priority)
{
	SetValue(m_priority, priority);
}


QString CTaskComp::GetStartDate() const
{
	return m_startDate;
}


void CTaskComp::SetStartDate(const QString& startDate)
{
	SetValue(m_startDate, startDate);
}


QString CTaskComp::GetDueDate() const
{
	return m_dueDate;
}


void CTaskComp::SetDueDate(const QString& dueDate)
{
	SetValue(m_dueDate, dueDate);
}


int CTaskComp::GetPlannedEffort() const
{
	return m_plannedEffort;
}


void CTaskComp::SetPlannedEffort(int minutes)
{
	SetValue(m_plannedEffort, qMax(0, minutes));
}


QString CTaskComp::GetCreatedAt() const
{
	return m_createdAt;
}


void CTaskComp::SetCreatedAt(const QString& createdAt)
{
	SetValue(m_createdAt, createdAt);
}


QString CTaskComp::GetUpdatedAt() const
{
	return m_updatedAt;
}


void CTaskComp::SetUpdatedAt(const QString& updatedAt)
{
	SetValue(m_updatedAt, updatedAt);
}


QString CTaskComp::GetCompletedAt() const
{
	return m_completedAt;
}


void CTaskComp::SetCompletedAt(const QString& completedAt)
{
	SetValue(m_completedAt, completedAt);
}


// reimplemented (iser::ISerializable)

bool CTaskComp::Serialize(iser::IArchive& archive)
{
	istd::CChangeNotifier notifier(archive.IsStoring() ? nullptr : this);

	bool retVal = true;

	retVal = retVal && SerializeLeaf(archive, "Id", "Id", m_id);
	retVal = retVal && SerializeLeaf(archive, "Number", "Number", m_number);
	retVal = retVal && SerializeLeaf(archive, "Title", "Title", m_title);
	retVal = retVal && SerializeLeaf(archive, "Description", "Description", m_description);
	retVal = retVal && SerializeLeaf(archive, "TicketId", "Ticket ID", m_ticketId);
	retVal = retVal && SerializeLeaf(archive, "ProjectId", "Project ID", m_projectId);
	retVal = retVal && SerializeLeaf(archive, "AssigneeId", "Assignee ID", m_assigneeId);
	retVal = retVal && iser::CPrimitiveTypesSerializer::SerializeContainer<QByteArrayList>(archive, m_watcherIds, "WatcherIds", "WatcherId");
	retVal = retVal && SerializeLeaf(archive, "CreatorId", "Creator ID", m_creatorId);

	iser::CArchiveTag statusTag("Status", "Status", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(statusTag);
	retVal = retVal && I_SERIALIZE_ENUM(TaskStatus, archive, m_status);
	retVal = retVal && archive.EndTag(statusTag);

	iser::CArchiveTag priorityTag("Priority", "Priority", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(priorityTag);
	retVal = retVal && I_SERIALIZE_ENUM(TaskPriority, archive, m_priority);
	retVal = retVal && archive.EndTag(priorityTag);

	retVal = retVal && SerializeLeaf(archive, "StartDate", "Start date", m_startDate);
	retVal = retVal && SerializeLeaf(archive, "DueDate", "Due date", m_dueDate);
	retVal = retVal && SerializeLeaf(archive, "PlannedEffort", "Planned effort", m_plannedEffort);
	retVal = retVal && SerializeLeaf(archive, "CreatedAt", "Created at", m_createdAt);
	retVal = retVal && SerializeLeaf(archive, "UpdatedAt", "Updated at", m_updatedAt);
	retVal = retVal && SerializeLeaf(archive, "CompletedAt", "Completed at", m_completedAt);

	return retVal;
}


// reimplemented (istd::IChangeable)

bool CTaskComp::CopyFrom(const IChangeable& object, CompatibilityMode /*mode*/)
{
	const ITask* srcPtr = dynamic_cast<const ITask*>(&object);
	if (srcPtr == nullptr){
		return false;
	}

	istd::CChangeNotifier notifier(this);

	m_id = srcPtr->GetId();
	m_number = srcPtr->GetNumber();
	m_title = srcPtr->GetTitle();
	m_description = srcPtr->GetDescription();
	m_ticketId = srcPtr->GetTicketId();
	m_projectId = srcPtr->GetProjectId();
	m_assigneeId = srcPtr->GetAssigneeId();
	m_watcherIds = srcPtr->GetWatcherIds();
	m_creatorId = srcPtr->GetCreatorId();
	m_status = srcPtr->GetStatus();
	m_priority = srcPtr->GetPriority();
	m_startDate = srcPtr->GetStartDate();
	m_dueDate = srcPtr->GetDueDate();
	m_plannedEffort = srcPtr->GetPlannedEffort();
	m_createdAt = srcPtr->GetCreatedAt();
	m_updatedAt = srcPtr->GetUpdatedAt();
	m_completedAt = srcPtr->GetCompletedAt();

	return true;
}


bool CTaskComp::IsEqual(const IChangeable& object) const
{
	const ITask* srcPtr = dynamic_cast<const ITask*>(&object);
	if (srcPtr == nullptr){
		return false;
	}

	return m_id == srcPtr->GetId()
				&& m_number == srcPtr->GetNumber()
				&& m_title == srcPtr->GetTitle()
				&& m_description == srcPtr->GetDescription()
				&& m_ticketId == srcPtr->GetTicketId()
				&& m_projectId == srcPtr->GetProjectId()
				&& m_assigneeId == srcPtr->GetAssigneeId()
				&& m_watcherIds == srcPtr->GetWatcherIds()
				&& m_creatorId == srcPtr->GetCreatorId()
				&& m_status == srcPtr->GetStatus()
				&& m_priority == srcPtr->GetPriority()
				&& m_startDate == srcPtr->GetStartDate()
				&& m_dueDate == srcPtr->GetDueDate()
				&& m_plannedEffort == srcPtr->GetPlannedEffort()
				&& m_createdAt == srcPtr->GetCreatedAt()
				&& m_updatedAt == srcPtr->GetUpdatedAt()
				&& m_completedAt == srcPtr->GetCompletedAt();
}


istd::IChangeableUniquePtr CTaskComp::CloneMe(CompatibilityMode mode) const
{
	istd::TUniqueInterfacePtr<CTaskComp> clonePtr(new CTaskComp());
	if (clonePtr->CopyFrom(*this, mode)){
		return clonePtr;
	}

	return nullptr;
}


bool CTaskComp::ResetData(CompatibilityMode /*mode*/)
{
	istd::CChangeNotifier notifier(this);

	m_id.clear();
	m_number = 0;
	m_title.clear();
	m_description.clear();
	m_ticketId.clear();
	m_projectId.clear();
	m_assigneeId.clear();
	m_watcherIds.clear();
	m_creatorId.clear();
	m_status = TS_PLANNED;
	m_priority = TP_MEDIUM;
	m_startDate.clear();
	m_dueDate.clear();
	m_plannedEffort = 0;
	m_createdAt.clear();
	m_updatedAt.clear();
	m_completedAt.clear();

	return true;
}


// private methods

template <typename Value>
void CTaskComp::SetValue(Value& member, const Value& value)
{
	if (member != value){
		istd::CChangeNotifier notifier(this);

		member = value;
	}
}


} // namespace imtdesk


