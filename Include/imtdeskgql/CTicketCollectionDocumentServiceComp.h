// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <ibase/IApplicationInfo.h>

// ImtCore includes
#include <imtdesk/ISupportTicket.h>
#include <imtdesk/ITicketAction.h>
#include <imtdesk/ITask.h>
#include <imtdesk/IEntityTypeProvider.h>
#include <imtdesk/IEntityReferenceStorage.h>
#include <imtchat/IChatMessage.h>
#include <imtchat/IChatService.h>
#include <imtchat/IAttachmentStorage.h>
#include <imtdoc/IDocumentService.h>
#include <imtdoc/IDocumentServiceEventHandler.h>
#include <imtbase/IObjectCollection.h>
#include <imtauth/IUserGroupInfoProvider.h>
#include <imtservergql/IDocumentAccessChecker.h>

// Generated includes
#include <GeneratedFiles/imtdesksdl/SDL/1.0/CPP/TicketCollectionDocumentService_fwd.h>


namespace imtdeskgql
{


/**
	Attributes of the ticket service that are declared apart from CTicketCollectionDocumentServiceComp: the static information of a component
	is built in one function, and the compiler of Windows (MSVC) limits the number of the objects with a constructor that a function may have (error C2603).
*/
class CTicketCollectionDocumentServiceAttr: public sdl::V1_0::imtdesk::CTicketCollectionDocumentServiceGqlHandlerCompBase
{
public:
	typedef sdl::V1_0::imtdesk::CTicketCollectionDocumentServiceGqlHandlerCompBase BaseClass;

	I_BEGIN_BASE_COMPONENT(CTicketCollectionDocumentServiceAttr)
		I_ASSIGN(m_ticketActionCollectionCompPtr, "TicketActionCollection", "Collection of ticket actions (history)", false, "TicketActionCollection");
		I_ASSIGN(m_ticketActionFactCompPtr, "TicketActionFactory", "Factory of ticket action instances", false, "TicketActionFactory");
		I_ASSIGN(m_dispatchPermissionIdAttrPtr, "DispatchPermissionId", "Permission allowing to assign and schedule any ticket; empty - administrators only", false, "");
		I_ASSIGN(m_viewAllPermissionIdAttrPtr, "ViewAllPermissionId", "Permission allowing to see the tickets not assigned to the user; empty - administrators only", false, "");
		I_ASSIGN(m_assignPermissionIdAttrPtr, "AssignPermissionId", "Permission allowing to assign tickets to other users; replaces DispatchPermissionId for the assignment; empty - no separate permission", false, "");
		I_ASSIGN(m_schedulePermissionIdAttrPtr, "SchedulePermissionId", "Permission allowing to set the start date, the due date and the planned effort of tickets; empty - no separate permission", false, "");
		I_ASSIGN(m_taskCollectionCompPtr, "TaskCollection", "Collection of tasks; if given, assigning a ticket plans the tasks of its assignees", false, "TaskCollection");
		I_ASSIGN(m_taskFactCompPtr, "TaskFactory", "Factory of the tasks planned for the assignees of a ticket", false, "TaskFactory");
	I_END_COMPONENT

protected:
	I_REF(imtbase::IObjectCollection, m_ticketActionCollectionCompPtr);
	I_FACT(imtdesk::ITicketAction, m_ticketActionFactCompPtr);
	I_ATTR(QByteArray, m_dispatchPermissionIdAttrPtr);
	I_ATTR(QByteArray, m_viewAllPermissionIdAttrPtr);
	I_ATTR(QByteArray, m_assignPermissionIdAttrPtr);
	I_ATTR(QByteArray, m_schedulePermissionIdAttrPtr);
	I_REF(imtbase::IObjectCollection, m_taskCollectionCompPtr);
	I_FACT(imtdesk::ITask, m_taskFactCompPtr);
};


class CTicketCollectionDocumentServiceComp:
			public CTicketCollectionDocumentServiceAttr,
			virtual public imtdoc::IDocumentServiceEventHandler,
			virtual public imtservergql::IDocumentAccessChecker
{
public:
	typedef CTicketCollectionDocumentServiceAttr BaseClass;

	I_BEGIN_COMPONENT(CTicketCollectionDocumentServiceComp)
		I_REGISTER_INTERFACE(imtdoc::IDocumentServiceEventHandler)
		I_REGISTER_INTERFACE(imtservergql::IDocumentAccessChecker)
		I_ASSIGN(m_documentManagerCompPtr, "CollectionDocumentService", "Collection document manager", false, "CollectionDocumentService");
		I_ASSIGN(m_ticketCollectionCompPtr, "TicketCollection", "Ticket collection for refreshing DB-computed fields after save", false, "TicketCollection");
		I_ASSIGN(m_messageCollectionCompPtr, "MessageCollection", "Collection of chat messages", false, "MessageCollection");
		I_ASSIGN(m_userCollectionCompPtr, "UserCollection", "Collection of users", true, "UserCollection");
		I_ASSIGN(m_chatServiceCompPtr, "ChatService", "Chat service for message and conversation management", false, "ChatService");
		I_ASSIGN(m_attachmentStorageCompPtr, "AttachmentStorage", "Storage service for binary attachments", true, "AttachmentStorage");
		I_ASSIGN(m_entityReferenceStorageCompPtr, "EntityReferenceStorage", "Storage service for entity references", true, "EntityReferenceStorage");
		I_ASSIGN(m_applicationInfoCompPtr, "ApplicationInfo", "Application info for ObjectLink URL construction", true, "ApplicationInfo");
		I_ASSIGN(m_userGroupInfoProviderCompPtr, "UserGroupInfoProvider", "User group info provider for permissions", true, "UserGroupInfoProvider");
		I_ASSIGN_MULTI_0(m_entityTypeProvidersCompPtr, "EntityTypeProviders", "Registered entity type providers", false);
	I_END_COMPONENT

protected:
	virtual sdl::V1_0::imtdesk::CTicketData OnGetTicketRepresentation(
				const sdl::V1_0::imtdesk::CGetTicketRepresentationGqlRequest& getTicketRepresentationRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CDocumentOperationStatus OnUpdateTicketFromRepresentation(
				const sdl::V1_0::imtdesk::CUpdateTicketFromRepresentationGqlRequest& updateTicketFromRepresentationRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtdesk::CTicketHistoryPayload OnTicketHistory(
				const sdl::V1_0::imtdesk::CTicketHistoryGqlRequest& ticketHistoryRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtdesk::CAddTicketResultPayload OnAddTicketResult(
				const sdl::V1_0::imtdesk::CAddTicketResultGqlRequest& addTicketResultRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtdesk::CAssignTicketPayload OnAssignTicket(
				const sdl::V1_0::imtdesk::CAssignTicketGqlRequest& assignTicketRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

	// reimplemented (imtdoc::IDocumentServiceEventHandler)
	virtual bool ProcessEvent(imtdoc::CEventBase* eventPtr) override;

	// reimplemented (imtservergql::IDocumentAccessChecker)
	virtual bool CheckDocumentAccess(
				const imtgql::CGqlRequest& gqlRequest,
				const QByteArray& objectId,
				imtauth::IDocumentShareInfo::AccessLevel accessLevel,
				QString& errorMessage) const override;

private:
	struct TicketHistorySnapshot
	{
		imtdesk::ISupportTicket::WorkflowStatus workflowStatus = imtdesk::ISupportTicket::WS_NEW;
		QByteArrayList assigneeIds;
		QString startDate;
		QString dueDate;
		imtdesk::ISupportTicket::TicketPriority priority = imtdesk::ISupportTicket::TP_MEDIUM;
	};

	/**
		Saves the comments of a representation that are new, edited or deleted.
		Their author is always \c userId. A locked ticket refuses all of them.
	*/
	bool UpdateComments(
				const sdl::V1_0::imtdesk::CTicketData& ticketInfo,
				const imtdesk::ISupportTicket& ticket,
				const QByteArray& userId,
				QString& errorMessage) const;

	static TicketHistorySnapshot TakeHistorySnapshot(const imtdesk::ISupportTicket& ticket);

	// The history is written before the ticket: the views read it again when they are told that the ticket changed.
	// Returns the IDs of the written entries, for RemoveTicketActions() if the ticket could not be saved.
	QByteArrayList RecordTicketChanges(const TicketHistorySnapshot& before, const imtdesk::ISupportTicket& after, const QByteArray& userId) const;
	void RemoveTicketActions(const QByteArrayList& actionIds) const;
	QByteArray RecordTicketAction(
				const QByteArray& ticketId,
				const QByteArray& userId,
				const QByteArray& actionTypeId,
				const QString& actionName,
				const QString& description) const;
	QString GetUserDisplayName(const QByteArray& userId) const;
	QByteArray GetViewAllPermissionId() const;
	QByteArray GetAssignPermissionId() const;
	QByteArray GetSchedulePermissionId() const;

	/**
		Plans the tasks of the assignees of a saved ticket (see SyncTasksWithTicketAssignees). True without the task collection.
	*/
	bool SyncTicketTasks(const imtdesk::ISupportTicket& ticket, const QByteArray& userId, bool applySchedule, QString& errorMessage) const;

	I_REF(imtdoc::IDocumentService, m_documentManagerCompPtr);
	I_REF(imtbase::IObjectCollection, m_ticketCollectionCompPtr);
	I_REF(imtbase::IObjectCollection, m_messageCollectionCompPtr);
	I_REF(imtbase::IObjectCollection, m_userCollectionCompPtr);
	I_REF(imtchat::IChatService, m_chatServiceCompPtr);
	I_REF(imtchat::IAttachmentStorage, m_attachmentStorageCompPtr);
	I_REF(imtdesk::IEntityReferenceStorage, m_entityReferenceStorageCompPtr);
	I_REF(ibase::IApplicationInfo, m_applicationInfoCompPtr);
	I_REF(imtauth::IUserGroupInfoProvider, m_userGroupInfoProviderCompPtr);
	I_MULTIREF(imtdesk::IEntityTypeProvider, m_entityTypeProvidersCompPtr);
};


} // namespace imtdeskgql

