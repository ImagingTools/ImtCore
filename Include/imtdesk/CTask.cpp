// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdesk/CTask.h>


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

QByteArray CTask::GetId() const
{
	return m_id;
}


void CTask::SetId(const QByteArray& id)
{
	SetValue(m_id, id);
}


int CTask::GetNumber() const
{
	return m_number;
}


void CTask::SetNumber(int number)
{
	SetValue(m_number, number);
}


QString CTask::GetTitle() const
{
	return m_title;
}


void CTask::SetTitle(const QString& title)
{
	SetValue(m_title, title);
}


QString CTask::GetDescription() const
{
	return m_description;
}


void CTask::SetDescription(const QString& description)
{
	SetValue(m_description, description);
}


QByteArray CTask::GetTicketId() const
{
	return m_ticketId;
}


void CTask::SetTicketId(const QByteArray& ticketId)
{
	SetValue(m_ticketId, ticketId);
}


QByteArray CTask::GetProjectId() const
{
	return m_projectId;
}


void CTask::SetProjectId(const QByteArray& projectId)
{
	SetValue(m_projectId, projectId);
}


QByteArray CTask::GetAssigneeId() const
{
	return m_assigneeId;
}


void CTask::SetAssigneeId(const QByteArray& assigneeId)
{
	SetValue(m_assigneeId, assigneeId);
}


QByteArrayList CTask::GetWatcherIds() const
{
	return m_watcherIds;
}


void CTask::SetWatcherIds(const QByteArrayList& watcherIds)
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


QByteArray CTask::GetCreatorId() const
{
	return m_creatorId;
}


void CTask::SetCreatorId(const QByteArray& creatorId)
{
	SetValue(m_creatorId, creatorId);
}


ITask::TaskStatus CTask::GetStatus() const
{
	return m_status;
}


void CTask::SetStatus(TaskStatus status)
{
	SetValue(m_status, status);
}


ITask::TaskPriority CTask::GetPriority() const
{
	return m_priority;
}


void CTask::SetPriority(TaskPriority priority)
{
	SetValue(m_priority, priority);
}


QString CTask::GetStartDate() const
{
	return m_startDate;
}


void CTask::SetStartDate(const QString& startDate)
{
	SetValue(m_startDate, startDate);
}


QString CTask::GetDueDate() const
{
	return m_dueDate;
}


void CTask::SetDueDate(const QString& dueDate)
{
	SetValue(m_dueDate, dueDate);
}


int CTask::GetPlannedEffort() const
{
	return m_plannedEffort;
}


void CTask::SetPlannedEffort(int minutes)
{
	SetValue(m_plannedEffort, qMax(0, minutes));
}


QString CTask::GetCreatedAt() const
{
	return m_createdAt;
}


void CTask::SetCreatedAt(const QString& createdAt)
{
	SetValue(m_createdAt, createdAt);
}


QString CTask::GetUpdatedAt() const
{
	return m_updatedAt;
}


void CTask::SetUpdatedAt(const QString& updatedAt)
{
	SetValue(m_updatedAt, updatedAt);
}


QString CTask::GetCompletedAt() const
{
	return m_completedAt;
}


void CTask::SetCompletedAt(const QString& completedAt)
{
	SetValue(m_completedAt, completedAt);
}


// reimplemented (iser::ISerializable)

bool CTask::Serialize(iser::IArchive& archive)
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

bool CTask::CopyFrom(const IChangeable& object, CompatibilityMode /*mode*/)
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


bool CTask::IsEqual(const IChangeable& object) const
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


istd::IChangeableUniquePtr CTask::CloneMe(CompatibilityMode mode) const
{
	istd::TUniqueInterfacePtr<CTask> clonePtr(new CTask());
	if (clonePtr->CopyFrom(*this, mode)){
		return clonePtr;
	}

	return nullptr;
}


bool CTask::ResetData(CompatibilityMode /*mode*/)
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
void CTask::SetValue(Value& member, const Value& value)
{
	if (member != value){
		istd::CChangeNotifier notifier(this);

		member = value;
	}
}


} // namespace imtdesk


