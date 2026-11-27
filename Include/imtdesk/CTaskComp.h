// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <icomp/CComponentBase.h>
#include <istd/IChangeable.h>

// ImtCore includes
#include <imtdesk/ITask.h>


namespace imtdesk
{


class CTaskComp:
			public icomp::CComponentBase,
			virtual public ITask
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTaskComp)
		I_REGISTER_INTERFACE(ITask);
		I_REGISTER_INTERFACE(iser::ISerializable);
		I_REGISTER_INTERFACE(istd::IChangeable);
	I_END_COMPONENT

	// reimplemented (imtdesk::ITask)
	virtual QByteArray GetId() const override;
	virtual void SetId(const QByteArray& id) override;
	virtual int GetNumber() const override;
	virtual void SetNumber(int number) override;
	virtual QString GetTitle() const override;
	virtual void SetTitle(const QString& title) override;
	virtual QString GetDescription() const override;
	virtual void SetDescription(const QString& description) override;
	virtual QByteArray GetTicketId() const override;
	virtual void SetTicketId(const QByteArray& ticketId) override;
	virtual QByteArray GetProjectId() const override;
	virtual void SetProjectId(const QByteArray& projectId) override;
	virtual QByteArray GetAssigneeId() const override;
	virtual void SetAssigneeId(const QByteArray& assigneeId) override;
	virtual QByteArrayList GetWatcherIds() const override;
	virtual void SetWatcherIds(const QByteArrayList& watcherIds) override;
	virtual QByteArray GetCreatorId() const override;
	virtual void SetCreatorId(const QByteArray& creatorId) override;
	virtual TaskStatus GetStatus() const override;
	virtual void SetStatus(TaskStatus status) override;
	virtual TaskPriority GetPriority() const override;
	virtual void SetPriority(TaskPriority priority) override;
	virtual QString GetStartDate() const override;
	virtual void SetStartDate(const QString& startDate) override;
	virtual QString GetDueDate() const override;
	virtual void SetDueDate(const QString& dueDate) override;
	virtual int GetPlannedEffort() const override;
	virtual void SetPlannedEffort(int minutes) override;
	virtual QString GetCreatedAt() const override;
	virtual void SetCreatedAt(const QString& createdAt) override;
	virtual QString GetUpdatedAt() const override;
	virtual void SetUpdatedAt(const QString& updatedAt) override;
	virtual QString GetCompletedAt() const override;
	virtual void SetCompletedAt(const QString& completedAt) override;

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;

	// reimplemented (istd::IChangeable)
	virtual bool CopyFrom(const IChangeable& object, CompatibilityMode mode = CM_WITHOUT_REFS) override;
	virtual bool IsEqual(const IChangeable& object) const override;
	virtual istd::IChangeableUniquePtr CloneMe(CompatibilityMode mode = CM_WITHOUT_REFS) const override;
	virtual bool ResetData(CompatibilityMode mode = CM_WITHOUT_REFS) override;

private:
	template <typename Value>
	void SetValue(Value& member, const Value& value);

private:
	QByteArray m_id;
	int m_number = 0;
	QString m_title;
	QString m_description;
	QByteArray m_ticketId;
	QByteArray m_projectId;
	QByteArray m_assigneeId;
	QByteArrayList m_watcherIds;
	QByteArray m_creatorId;
	TaskStatus m_status = TS_PLANNED;
	TaskPriority m_priority = TP_MEDIUM;
	QString m_startDate;
	QString m_dueDate;
	int m_plannedEffort = 0;
	QString m_createdAt;
	QString m_updatedAt;
	QString m_completedAt;
};


} // namespace imtdesk


