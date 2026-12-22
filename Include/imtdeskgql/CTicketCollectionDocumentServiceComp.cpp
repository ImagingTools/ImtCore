// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdeskgql/CTicketCollectionDocumentServiceComp.h>
#include <GeneratedFiles/imtdesksdl/SDL/1.0/CPP/TicketCollectionDocumentService.h>


// ACF includes
#include <istd/TDelPtr.h>
#include <iprm/CParamsSet.h>

// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QFileInfo>
#include <QtCore/QUuid>

// ImtCore includes
#include <imtdesk/ISupportTicket.h>
#include <imtchat/IChatMessage.h>
#include <imtchat/IChatService.h>
#include <imtchat/IAttachmentStorage.h>
#include <imtchat/IConversation.h>
#include <imtbase/IObjectCollectionIterator.h>
#include <imtbase/CComplexCollectionFilter.h>
#include <imtdeskgql/imtdeskgql.h>
#include <imtdeskgql/TicketPermissions.h>
#include <imtdeskgql/TaskHelpers.h>
#include <imtdoc/CDocumentSavedEvent.h>
#include <imtdoc/imtdoc.h>
#include <imtauth/IUserGroupInfoProvider.h>
#include <imtauth/imtauth.h>
#include <imtgql/IGqlContext.h>
#include <imtservergql/imtservergql.h>


namespace imtdeskgql
{


namespace
{


QString WorkflowStatusName(imtdesk::ISupportTicket::WorkflowStatus status)
{
	switch (status){
	case imtdesk::ISupportTicket::WS_NEW: return QStringLiteral("New");
	case imtdesk::ISupportTicket::WS_TRIAGED: return QStringLiteral("Triaged");
	case imtdesk::ISupportTicket::WS_ASSIGNED: return QStringLiteral("Assigned");
	case imtdesk::ISupportTicket::WS_IN_PROGRESS: return QStringLiteral("InProgress");
	case imtdesk::ISupportTicket::WS_ON_HOLD: return QStringLiteral("OnHold");
	case imtdesk::ISupportTicket::WS_RESOLVED: return QStringLiteral("Resolved");
	case imtdesk::ISupportTicket::WS_CLOSED: return QStringLiteral("Closed");
	case imtdesk::ISupportTicket::WS_REJECTED: return QStringLiteral("Rejected");
	}

	return QString();
}


QString PriorityName(imtdesk::ISupportTicket::TicketPriority priority)
{
	switch (priority){
	case imtdesk::ISupportTicket::TP_LOW: return QStringLiteral("Low");
	case imtdesk::ISupportTicket::TP_MEDIUM: return QStringLiteral("Medium");
	case imtdesk::ISupportTicket::TP_HIGH: return QStringLiteral("High");
	case imtdesk::ISupportTicket::TP_CRITICAL: return QStringLiteral("Critical");
	}

	return QString();
}


} // namespace


// protected methods

// reimplemented (CTicketCollectionDocumentServiceGqlHandlerCompBase)

sdl::V1_0::imtdesk::CTicketData CTicketCollectionDocumentServiceComp::OnGetTicketRepresentation(
			const sdl::V1_0::imtdesk::CGetTicketRepresentationGqlRequest& getTicketRepresentationRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtdesk::GetTicketRepresentationRequestArguments arguments = getTicketRepresentationRequest.GetRequestedArguments();
	QByteArray workspaceId = imtservergql::GetDocumentWorkspaceId(gqlRequest);

	QByteArray objectId;
	istd::IChangeableSharedPtr documentPtr;
	if (arguments.input->id){
		objectId = *arguments.input->id;

		m_documentManagerCompPtr->GetDocumentData(workspaceId, objectId, documentPtr);
	}

	if (!documentPtr.IsValid()){
		return sdl::V1_0::imtdesk::CTicketData();
	}

	imtdesk::ISupportTicket* ticketPtr = dynamic_cast<imtdesk::ISupportTicket*>(documentPtr.GetPtr());
	if (ticketPtr == nullptr){
		return sdl::V1_0::imtdesk::CTicketData();
	}

	sdl::V1_0::imtdesk::CTicketData response;
	response.id = ticketPtr->GetId();
	response.number = ticketPtr->GetNumber();
	response.title = ticketPtr->GetTitle();
	response.description = ticketPtr->GetDescription();
	response.assigneeIds.Emplace().FromList(ticketPtr->GetAssigneeIds());

	response.assignees.Emplace();
	QList<sdl::V1_0::imtdesk::CAssigneeData> assigneeList;
	for (const QByteArray& userId : ticketPtr->GetAssigneeIds()){
		sdl::V1_0::imtdesk::CAssigneeData assignee;
		assignee.id = userId;
		if (m_userCollectionCompPtr.IsValid()){
			assignee.name = imtauth::GetUserName(*m_userCollectionCompPtr, userId);
		}
		assigneeList << assignee;
	}
	response.assignees->FromList(assigneeList);
	response.reporterId = ticketPtr->GetReporterId();
	response.conversationId = ticketPtr->GetConversationId();
	response.messageId = ticketPtr->GetMessageId();
	response.labelIds.Emplace().FromList(ticketPtr->GetLabelIds());
	response.locked = ticketPtr->IsLocked();
	response.lockReason = ticketPtr->GetLockReason();
	response.createdAt = ticketPtr->GetCreatedAt();
	response.updatedAt = ticketPtr->GetUpdatedAt();
	response.closedAt = ticketPtr->GetClosedAt();
	response.resolvedAt = ticketPtr->GetResolvedAt();
	response.ticketType = imtdeskgql::GetSdlTypeFromTicketType(ticketPtr->GetTicketType());
	response.priority = imtdeskgql::GetSdlTypeFromPriorityType(ticketPtr->GetPriority());
	response.status = imtdeskgql::GetSdlTypeFromStatusType(ticketPtr->GetStatus());
	response.stateReason = imtdeskgql::GetSdlTypeFromStateReason(ticketPtr->GetStateReason());
	response.workflowStatus = imtdeskgql::GetSdlTypeFromWorkflowStatus(ticketPtr->GetWorkflowStatus());
	response.startDate = ticketPtr->GetStartDate();
	response.dueDate = ticketPtr->GetDueDate();
	response.plannedEffort = ticketPtr->GetPlannedEffort();
	response.sourceKind = imtdeskgql::GetSdlTypeFromSourceKind(ticketPtr->GetSourceKind());
	if (ticketPtr->GetSourceKind() == imtdesk::ISupportTicket::SK_EXTERNAL){
		response.connectorId = ticketPtr->GetConnectorId();
	}
	response.projectId = ticketPtr->GetProjectId();
	response.installedProductId = ticketPtr->GetInstalledProductId();

	// Permissions: visibility (admin / reporter / assignee / same-group as reporter).
	if (!HasTicketVisibility(gqlRequest.GetRequestContext(), ticketPtr, m_userCollectionCompPtr.GetPtr(), m_userGroupInfoProviderCompPtr.GetPtr(), GetViewAllPermissionId())){
		errorMessage = QStringLiteral("Permission denied: you do not have access to this ticket");
		return sdl::V1_0::imtdesk::CTicketData();
	}

	response.accessLevel = GetTicketAccessLevel(
			gqlRequest.GetRequestContext(), ticketPtr, m_userCollectionCompPtr.GetPtr(), m_userGroupInfoProviderCompPtr.GetPtr());

	// Load entity references by IDs from the EntityReferences table via IEntityReferenceStorage
	QByteArrayList entityRefIds = ticketPtr->GetEntityReferences();
	if (!entityRefIds.isEmpty() && m_entityReferenceStorageCompPtr.IsValid()){
		response.entityReferences.Emplace();
		QList<sdl::V1_0::imtdesk::CEntityReference> refList;

		QString applicationId;
		if (m_applicationInfoCompPtr.IsValid()){
			applicationId = m_applicationInfoCompPtr->GetApplicationAttribute(ibase::IApplicationInfo::AA_APPLICATION_ID);
		}

		for (const QByteArray& refId : std::as_const(entityRefIds)){
			QString entityType;
			QByteArray entityId;
			QString displayName;
			QString entityUrl;

			if (!m_entityReferenceStorageCompPtr->GetEntityReference(refId, entityType, entityId, displayName, entityUrl)){
				continue;
			}

			sdl::V1_0::imtdesk::CEntityReference ref;
			ref.entityType = entityType;
			ref.entityId = entityId;
			ref.displayName = displayName;

			// Build ObjectLink for navigation
			sdl::V1_0::imtbase::CObjectLink entityLink;
			entityLink.id = ref.entityId;
			entityLink.name = displayName;

			// Extract typeId from path (format: collectionId/typeId/entityId)
			QStringList pathParts = entityUrl.split('/');
			if (pathParts.size() >= 2){
				entityLink.typeId = pathParts[1].toUtf8();
			} else {
				entityLink.typeId = entityType.toUtf8();
			}

			sdl::V1_0::imtbase::CUrlParam urlParam;
			urlParam.scheme = QStringLiteral("applink");
			urlParam.host = applicationId;
			urlParam.path = entityUrl;
			entityLink.url = urlParam;

			ref.entityLink = entityLink;
			refList << ref;
		}
		response.entityReferences->FromList(refList);
		if (response.entityReferences->isEmpty()){
			response.entityReferences.Reset();
		}
	}

	if (m_entityTypeProvidersCompPtr.IsValid()){
		// Populate available entity types from registered providers (I_MULTIREF)
		// EntityTypeId also serves as the collectionId for browsing entities
		response.entityTypes.Emplace();
		QList<sdl::V1_0::imtdesk::CEntityType> typeList;
		for (int i = 0; i < m_entityTypeProvidersCompPtr.GetCount(); ++i){
			sdl::V1_0::imtdesk::CEntityType et;
			et.id = m_entityTypeProvidersCompPtr[i]->GetEntityTypeId();
			et.name = m_entityTypeProvidersCompPtr[i]->GetEntityTypeName();
			typeList << et;
		}
		response.entityTypes->FromList(typeList);
	}

	// Load messages from the Messages collection filtered by ConversationId
	QByteArray conversationId = ticketPtr->GetConversationId();
	if (!conversationId.isEmpty() && m_messageCollectionCompPtr.IsValid()){
		CIdParam conversationIdParam(conversationId);

		imtbase::IComplexCollectionFilter::FieldMetaInfo sortInfo;
		sortInfo.flags = imtbase::IComplexCollectionFilter::SO_SORT;
		sortInfo.sortingOrder = imtbase::IComplexCollectionFilter::SO_ASC;

		imtbase::CComplexCollectionFilter sortFilter;
		sortFilter.SetFields({imtbase::IComplexCollectionFilter::FieldInfo(QByteArrayLiteral("CreatedAt"), sortInfo)});

		iprm::CParamsSet paramsSet;
		paramsSet.SetEditableParameter("ConversationId", &conversationIdParam);
		paramsSet.SetEditableParameter(QByteArrayLiteral("ComplexFilter"), &sortFilter);

		istd::TDelPtr<imtbase::IObjectCollectionIterator> iteratorPtr(
					m_messageCollectionCompPtr->CreateObjectCollectionIterator(QByteArray(), 0, -1, &paramsSet));

		if (iteratorPtr.IsValid()){
			response.comments.Emplace();

			QList<sdl::V1_0::imtdesk::CTicketComment> itemList;

			while (iteratorPtr->Next()){
				imtbase::IObjectCollection::DataPtr dataPtr;
				if (iteratorPtr->GetObjectData(dataPtr)){
					const imtchat::IChatMessage* msgPtr = dynamic_cast<const imtchat::IChatMessage*>(dataPtr.GetPtr());
					if (msgPtr != nullptr){
						sdl::V1_0::imtdesk::CTicketComment itemData;
						itemData.id = msgPtr->GetId();
						itemData.userId = msgPtr->GetSenderId();

						itemData.userName = "";
						imtbase::IObjectCollection::DataPtr dataPtr;
						if (m_userCollectionCompPtr.IsValid()){
							if (m_userCollectionCompPtr->GetObjectData(*itemData.userId, dataPtr)){
								const imtauth::IUserInfo* userInfoPtr = dynamic_cast<const imtauth::IUserInfo*>(dataPtr.GetPtr());
								if (userInfoPtr != nullptr){
									itemData.userName = userInfoPtr->GetName();
								}
							}
						}

						itemData.timestamp = msgPtr->GetCreatedAt();
						itemData.content = msgPtr->GetContent();

						// Mark the message as edited when its updatedAt timestamp
						// was set by IChatService::EditMessage (SendMessage does
						// not populate updatedAt, so a non-empty value reliably
						// indicates a subsequent edit).
						QString updatedAt = msgPtr->GetUpdatedAt();
						if (!updatedAt.isEmpty() && updatedAt != msgPtr->GetCreatedAt()){
							itemData.edited = true;
						}

						QByteArrayList attachmentIds = msgPtr->GetAttachmentIds();
						if (!attachmentIds.isEmpty()){
							itemData.attachments.Emplace();
							QList<sdl::V1_0::imtdesk::CAttachment> attachmentList;
							for (const QByteArray& aid : std::as_const(attachmentIds)){
								sdl::V1_0::imtdesk::CAttachment att;
								att.id = aid;
								// Build HTTP download URL — aid is a pure UUID from the DB.
								// Append file extension so the GET endpoint returns the correct MIME type.
								QString httpUrl = QStringLiteral("../../files/%1").arg(aid);
								if (m_attachmentStorageCompPtr.IsValid()){
									QByteArray data;
									QString fileName;
									QString mimeType;
									if (m_attachmentStorageCompPtr->GetAttachment(aid, data, fileName, mimeType)){
										att.fileName = fileName;
										att.mimeType = mimeType;
										QString ext = QFileInfo(fileName).suffix().toLower();
										if (!ext.isEmpty()){
											httpUrl = QStringLiteral("../../files/%1.%2").arg(QString::fromUtf8(aid), ext);
										}
									}
								}
								att.preview = httpUrl;
								attachmentList << att;
							}
							itemData.attachments->FromList(attachmentList);
						}

						QStringList reactions = msgPtr->GetReactions();
						if (!reactions.isEmpty()){
							itemData.reactions.Emplace();
							itemData.reactions->FromList(reactions);
						}

						// Reply-to context
						QByteArray replyToId = msgPtr->GetReplyToId();
						if (!replyToId.isEmpty()){
							itemData.replyToId = replyToId;
							// Resolve reply-to content and user name from the referenced message
							imtbase::IObjectCollection::DataPtr replyDataPtr;
							if (m_messageCollectionCompPtr.IsValid() && m_messageCollectionCompPtr->GetObjectData(replyToId, replyDataPtr)){
								const imtchat::IChatMessage* replyMsgPtr = dynamic_cast<const imtchat::IChatMessage*>(replyDataPtr.GetPtr());
								if (replyMsgPtr != nullptr){
									itemData.replyToContent = replyMsgPtr->GetContent();
									QByteArray replySenderId = replyMsgPtr->GetSenderId();
									if (m_userCollectionCompPtr.IsValid()){
										imtbase::IObjectCollection::DataPtr replyUserDataPtr;
										if (m_userCollectionCompPtr->GetObjectData(replySenderId, replyUserDataPtr)){
											const imtauth::IUserInfo* replyUserInfoPtr = dynamic_cast<const imtauth::IUserInfo*>(replyUserDataPtr.GetPtr());
											if (replyUserInfoPtr != nullptr){
												itemData.replyToUserName = replyUserInfoPtr->GetName();
											}
										}
									}
								}
							}
						}

						itemList << itemData;
					}
				}
			}

			response.comments->FromList(itemList);

			if (response.comments->isEmpty()){
				response.comments.Reset();
			}
		}
	}

	return response;
}


sdl::V1_0::imtbase::CDocumentOperationStatus CTicketCollectionDocumentServiceComp::OnUpdateTicketFromRepresentation(
			const sdl::V1_0::imtdesk::CUpdateTicketFromRepresentationGqlRequest& updateTicketFromRepresentationRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtdesk::UpdateTicketFromRepresentationRequestArguments arguments = updateTicketFromRepresentationRequest.GetRequestedArguments();
	sdl::V1_0::imtbase::CDocumentOperationStatus response;
	response.status = sdl::V1_0::imtbase::EDocumentOperationStatus::Failed;

	QByteArray documentId;
	if (arguments.input->documentId){
		documentId = *arguments.input->documentId;
	}

	sdl::V1_0::imtdesk::CTicketData ticketInfo;
	if (arguments.input->ticket){
		ticketInfo = *arguments.input->ticket;
	}

	QByteArray userId;
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr != nullptr){
		userId = gqlContextPtr->GetUserId();
	}

	QByteArray workspaceId = imtservergql::GetDocumentWorkspaceId(gqlRequest);

	istd::IChangeableSharedPtr documentPtr;
	m_documentManagerCompPtr->GetDocumentData(workspaceId, documentId, documentPtr);
	if (!documentPtr.IsValid()){
		response.status = sdl::V1_0::imtbase::EDocumentOperationStatus::InvalidDocumentId;
		return response;
	}

	imtdesk::ISupportTicket* ticketPtr = dynamic_cast<imtdesk::ISupportTicket*>(documentPtr.GetPtr());
	if (ticketPtr == nullptr){
		response.status = sdl::V1_0::imtbase::EDocumentOperationStatus::InvalidDocumentId;
		return response;
	}

	// Permission check: only admin, reporter, or assignee can edit
	if (!CanEditTicket(gqlRequest.GetRequestContext(), ticketPtr)){
		errorMessage = QStringLiteral("Permission denied: you cannot edit this ticket");
		response.status = sdl::V1_0::imtbase::EDocumentOperationStatus::Failed;
		return response;
	}

	const TicketHistorySnapshot historyBefore = TakeHistorySnapshot(*ticketPtr);

	// Lock permission: only admin or reporter can change lock state
	if (ticketInfo.locked){
		if (*ticketInfo.locked != ticketPtr->IsLocked() && !CanLockTicket(gqlRequest.GetRequestContext(), ticketPtr)){
			errorMessage = QStringLiteral("Permission denied: only the reporter can lock/unlock this ticket");
			response.status = sdl::V1_0::imtbase::EDocumentOperationStatus::Failed;
			return response;
		}
	}

	const bool canEditCoreFields = CanLockTicket(gqlRequest.GetRequestContext(), ticketPtr);
	const bool titleChanged = ticketInfo.title && *ticketInfo.title != ticketPtr->GetTitle();
	const bool descriptionChanged = ticketInfo.description && *ticketInfo.description != ticketPtr->GetDescription();
	QByteArrayList newAssigneeIds;
	bool hasNewAssigneeIds = false;
	if (ticketInfo.assignees){
		hasNewAssigneeIds = true;
		for (const auto& a : *ticketInfo.assignees){
			if (a && a->id){
				newAssigneeIds << *a->id;
			}
		}
	}
	else if (ticketInfo.assigneeIds){
		hasNewAssigneeIds = true;
		newAssigneeIds = ticketInfo.assigneeIds->ToList();
	}
	const bool assigneesChanged = hasNewAssigneeIds && newAssigneeIds != ticketPtr->GetAssigneeIds();
	const bool ticketTypeChanged = ticketInfo.ticketType
			&& imtdeskgql::GetTicketTypeFromSdlType(*ticketInfo.ticketType) != ticketPtr->GetTicketType();
	const bool priorityChanged = ticketInfo.priority
			&& imtdeskgql::GetPriorityTypeFromSdlType(*ticketInfo.priority) != ticketPtr->GetPriority();
	const bool scheduleChanged = (ticketInfo.startDate && *ticketInfo.startDate != ticketPtr->GetStartDate())
			|| (ticketInfo.dueDate && *ticketInfo.dueDate != ticketPtr->GetDueDate())
			|| (ticketInfo.plannedEffort && *ticketInfo.plannedEffort != ticketPtr->GetPlannedEffort());
	if ((titleChanged || descriptionChanged || assigneesChanged || ticketTypeChanged || priorityChanged || scheduleChanged) && !canEditCoreFields){
		errorMessage = QStringLiteral("Permission denied: only reporter or admin can edit ticket fields");
		response.status = sdl::V1_0::imtbase::EDocumentOperationStatus::Failed;
		return response;
	}

	// Assigning other users needs a permission of its own, if one is given
	if (assigneesChanged
				&& AreOtherAssigneesChanged(gqlRequest.GetRequestContext(), ticketPtr->GetAssigneeIds(), newAssigneeIds)
				&& !CanAssignOthers(gqlRequest.GetRequestContext(), GetAssignPermissionId())){
		errorMessage = QStringLiteral("Permission denied: you are not allowed to assign tickets to other users");
		response.status = sdl::V1_0::imtbase::EDocumentOperationStatus::Failed;
		return response;
	}

	// Setting the schedule needs a permission of its own, if one is given
	if (scheduleChanged && !CanScheduleTickets(gqlRequest.GetRequestContext(), GetSchedulePermissionId())){
		errorMessage = QStringLiteral("Permission denied: you are not allowed to set the schedule of tickets");
		response.status = sdl::V1_0::imtbase::EDocumentOperationStatus::Failed;
		return response;
	}

	if (ticketInfo.title){
		ticketPtr->SetTitle(*ticketInfo.title);
	}

	if (ticketInfo.description){
		ticketPtr->SetDescription(*ticketInfo.description);
	}

	// Reporter can be set only for new tickets.
	// For existing tickets keep original reporter unchanged.
	if (ticketPtr->GetReporterId().isEmpty()){
		if (ticketInfo.reporterId && !ticketInfo.reporterId->isEmpty()){
			ticketPtr->SetReporterId(*ticketInfo.reporterId);
		}
		else{
			ticketPtr->SetReporterId(userId);
		}
	}

	if (hasNewAssigneeIds){
		ticketPtr->SetAssigneeIds(newAssigneeIds);
	}

	if (ticketInfo.conversationId){
		ticketPtr->SetConversationId(*ticketInfo.conversationId);
	}

	if (ticketInfo.messageId){
		ticketPtr->SetMessageId(*ticketInfo.messageId);
	}

	if (ticketInfo.labelIds){
		ticketPtr->SetLabelIds(ticketInfo.labelIds->ToList());
	}

	if (ticketInfo.locked){
		ticketPtr->SetLocked(*ticketInfo.locked);
	}

	if (ticketInfo.lockReason){
		ticketPtr->SetLockReason(*ticketInfo.lockReason);
	}

	if (ticketInfo.number){
		ticketPtr->SetNumber(*ticketInfo.number);
	}

	if (ticketInfo.createdAt){
		ticketPtr->SetCreatedAt(*ticketInfo.createdAt);
	}

	if (ticketInfo.updatedAt){
		ticketPtr->SetUpdatedAt(*ticketInfo.updatedAt);
	}

	if (ticketInfo.resolvedAt){
		ticketPtr->SetResolvedAt(*ticketInfo.resolvedAt);
	}

	if (ticketInfo.closedAt){
		ticketPtr->SetClosedAt(*ticketInfo.closedAt);
	}

	if (ticketInfo.ticketType){
		ticketPtr->SetTicketType(imtdeskgql::GetTicketTypeFromSdlType(*ticketInfo.ticketType));
	}

	if (ticketInfo.status){
		ticketPtr->SetStatus(imtdeskgql::GetStatusTypeFromSdlType(*ticketInfo.status));
	}

	if (ticketInfo.stateReason){
		ticketPtr->SetStateReason(imtdeskgql::GetStateReasonFromSdlType(*ticketInfo.stateReason));
	}

	if (ticketInfo.priority){
		ticketPtr->SetPriority(imtdeskgql::GetPriorityTypeFromSdlType(*ticketInfo.priority));
	}

	if (ticketInfo.startDate){
		ticketPtr->SetStartDate(*ticketInfo.startDate);
	}

	// The server of a product works for one installation: it does not change what a ticket is about
	const bool isServerRequest = gqlContextPtr != nullptr && !gqlContextPtr->GetServerProductId().isEmpty();
	if (ticketInfo.projectId && !isServerRequest){
		ticketPtr->SetProjectId(*ticketInfo.projectId);
	}

	if (ticketInfo.installedProductId && !isServerRequest){
		ticketPtr->SetInstalledProductId(*ticketInfo.installedProductId);
	}

	if (ticketInfo.dueDate){
		ticketPtr->SetDueDate(*ticketInfo.dueDate);
	}

	if (ticketInfo.plannedEffort){
		ticketPtr->SetPlannedEffort(qMax(0, int(*ticketInfo.plannedEffort)));
	}

	// The source of a ticket is not accepted from clients: only the request shows through which product it came.
	if (ticketPtr->GetNumber() == 0){
		imtdeskgql::ApplyTicketSource(*ticketPtr, gqlRequest.GetRequestContext());

		// Until tasks have their own UI the desk plans the work on the ticket: it gets the default task schedule
		imtdeskgql::ApplyDefaultSchedule(*ticketPtr);
	}

	const QString nowUtc = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
	if (ticketInfo.workflowStatus){
		imtdeskgql::ApplyWorkflowStatus(*ticketPtr, imtdeskgql::GetWorkflowStatusFromSdlType(*ticketInfo.workflowStatus), nowUtc);
	}
	else if (ticketInfo.status){
		imtdeskgql::SyncWorkflowStatusFromLegacyStatus(*ticketPtr);
	}
	else if (assigneesChanged && !newAssigneeIds.isEmpty()){
		const imtdesk::ISupportTicket::WorkflowStatus currentStatus = ticketPtr->GetWorkflowStatus();
		if (currentStatus == imtdesk::ISupportTicket::WS_NEW || currentStatus == imtdesk::ISupportTicket::WS_TRIAGED){
			imtdeskgql::ApplyWorkflowStatus(*ticketPtr, imtdesk::ISupportTicket::WS_ASSIGNED, nowUtc);
		}
	}

	// Write entity references via IEntityReferenceStorage (by analogy with Attachments)
	if (ticketInfo.entityReferences && m_entityReferenceStorageCompPtr.IsValid()){
		QByteArrayList newRefIds;
		for (const auto& ref : *ticketInfo.entityReferences){
			if (!ref){
				continue;
			}

			QString entityType = ref->entityType ? *ref->entityType : QString();
			QByteArray entityId = ref->entityId ? *ref->entityId : QByteArray();
			QString displayName = ref->displayName ? *ref->displayName : QString();

			// Extract navigation path from ObjectLink if available
			QString entityUrl;
			if (ref->entityLink && ref->entityLink->url && ref->entityLink->url->path){
				entityUrl = *ref->entityLink->url->path;
			}

			QByteArray refId = m_entityReferenceStorageCompPtr->CreateEntityReference(entityType, entityId, displayName, entityUrl);
			if (!refId.isEmpty()){
				newRefIds << refId;
			}
		}
		ticketPtr->SetEntityReferences(newRefIds);
	}

	// NOTE: Conversation is NOT created here — it is created in ProcessEvent
	// after the ticket is saved and assigned a number in the database.

	if (ticketInfo.comments){
		// Comments are saved as messages via IChatService
		// Messages are NOT part of the ticket document — they don't trigger document change
		QByteArray conversationId = ticketPtr->GetConversationId();
		if (!conversationId.isEmpty() && m_chatServiceCompPtr.IsValid()){
			for (const auto& sdlItem : *ticketInfo.comments){
				if (!sdlItem){
					continue;
				}
				// Existing messages (with id) may be edited or deleted.
				if (sdlItem->id && !sdlItem->id->isEmpty()){
					QByteArray messageId = *sdlItem->id;

					if (QUuid::fromString(QString::fromUtf8(messageId)).isNull()){
						continue;
					}

					// Delete request (explicit `deleted: true` flag from client).
					if (sdlItem->deleted && *sdlItem->deleted){
						m_chatServiceCompPtr->DeleteMessage(messageId, userId);
						continue;
					}

					// Edit request: when content or attachments have changed.
					if (sdlItem->content){
						imtbase::IObjectCollection::DataPtr msgDataPtr;
						if (m_messageCollectionCompPtr.IsValid()
								&& m_messageCollectionCompPtr->GetObjectData(messageId, msgDataPtr)){
							const imtchat::IChatMessage* existingMsgPtr =
									dynamic_cast<const imtchat::IChatMessage*>(msgDataPtr.GetPtr());
							if (existingMsgPtr != nullptr){
								// Collect updated attachment IDs from the SDL item.
								QByteArrayList editAttachmentIds;
								if (sdlItem->attachments){
									for (const auto& att : *sdlItem->attachments){
										if (!att){
											continue;
										}
										if (att->id && !att->id->isEmpty()){
											QByteArray attId = *att->id;
											int dotIdx = attId.lastIndexOf('.');
											if (dotIdx > 0){
												attId = attId.left(dotIdx);
											}
											editAttachmentIds << attId;
										}
									}
								}

								bool contentChanged = existingMsgPtr->GetContent() != *sdlItem->content;
								bool attachmentsChanged = existingMsgPtr->GetAttachmentIds() != editAttachmentIds;
								if (contentChanged || attachmentsChanged){
									m_chatServiceCompPtr->EditMessage(messageId, userId, *sdlItem->content, editAttachmentIds);
								}
							}
						}
					}
					continue;
				}

				QString content;
				if (sdlItem->content){
					content = *sdlItem->content;
				}

				QByteArray senderId = userId;
				if (sdlItem->userId && !sdlItem->userId->isEmpty()){
					senderId = *sdlItem->userId;
				}

				QByteArrayList attachmentIds;
				if (sdlItem->attachments){
					for (const auto& att : *sdlItem->attachments){
						if (!att){
							continue;
						}
						// Attachments are pre-uploaded via HTTP — the client sends
						// the attachment ID returned by the upload endpoint (uuid.ext).
						// Strip the file extension so the DB stores pure UUIDs
						// matching the Attachments table Id column.
						if (att->id && !att->id->isEmpty()){
							QByteArray attId = *att->id;
							int dotIdx = attId.lastIndexOf('.');
							if (dotIdx > 0){
								attId = attId.left(dotIdx);
							}
							attachmentIds << attId;
						}
					}
				}

				QByteArray replyToId;
				if (sdlItem->replyToId && !sdlItem->replyToId->isEmpty()){
					replyToId = *sdlItem->replyToId;
				}

				m_chatServiceCompPtr->SendMessage(conversationId, senderId, content, QByteArrayList() /*entityReferences*/, attachmentIds, replyToId);
			}
		}
	}

	if (m_documentManagerCompPtr->SetDocumentData(workspaceId, documentId, *ticketPtr) != imtdoc::IDocumentService::OS_OK){
		errorMessage = QStringLiteral("Unable to update document data. Error: SetDocumentData failed");
		response.message = errorMessage;
		return response;
	}

	// For new tickets (number == 0), do NOT auto-save — the user will save
	// manually via the Undo/Redo/Save commands panel in the editor.
	// For existing tickets (number > 0), save immediately after each change.
	if (ticketPtr->GetNumber() > 0){
		imtdoc::IDocumentService::TaskParams saveParams;
		saveParams.workspaceId = workspaceId;
		saveParams.documentId = documentId;
		QByteArray saveTaskId = m_documentManagerCompPtr->BeginDocumentTask(imtdoc::IDocumentService::TT_SAVE, saveParams);
		m_documentManagerCompPtr->WaitForTaskFinished(saveTaskId);

		RecordTicketChanges(historyBefore, *ticketPtr, userId);

		if ((assigneesChanged || scheduleChanged) && !SyncTicketTasks(*ticketPtr, userId, scheduleChanged, errorMessage)){
			response.message = errorMessage;
			return response;
		}
	}

	response.status = sdl::V1_0::imtbase::EDocumentOperationStatus::Success;

	return response;
}


sdl::V1_0::imtdesk::CTicketHistoryPayload CTicketCollectionDocumentServiceComp::OnTicketHistory(
			const sdl::V1_0::imtdesk::CTicketHistoryGqlRequest& ticketHistoryRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtdesk::CTicketHistoryPayload response;

	if (!m_ticketCollectionCompPtr.IsValid() || !m_ticketActionCollectionCompPtr.IsValid()){
		errorMessage = QStringLiteral("Ticket history is not configured");
		return response;
	}

	sdl::V1_0::imtdesk::TicketHistoryRequestArguments arguments = ticketHistoryRequest.GetRequestedArguments();
	QByteArray ticketId;
	if (arguments.input->ticketId){
		ticketId = *arguments.input->ticketId;
	}

	imtbase::IObjectCollection::DataPtr ticketDataPtr;
	const imtdesk::ISupportTicket* ticketPtr = nullptr;
	if (!ticketId.isEmpty() && m_ticketCollectionCompPtr->GetObjectData(ticketId, ticketDataPtr)){
		ticketPtr = dynamic_cast<const imtdesk::ISupportTicket*>(ticketDataPtr.GetPtr());
	}

	if (!HasTicketVisibility(gqlRequest.GetRequestContext(), ticketPtr, m_userCollectionCompPtr.GetPtr(), m_userGroupInfoProviderCompPtr.GetPtr(), GetViewAllPermissionId())){
		errorMessage = QStringLiteral("Permission denied: you do not have access to this ticket");
		return response;
	}

	CIdParam ticketIdParam(ticketId);

	imtbase::IComplexCollectionFilter::FieldMetaInfo sortInfo;
	sortInfo.flags = imtbase::IComplexCollectionFilter::SO_SORT;
	sortInfo.sortingOrder = imtbase::IComplexCollectionFilter::SO_ASC;

	imtbase::CComplexCollectionFilter sortFilter;
	sortFilter.SetFields({imtbase::IComplexCollectionFilter::FieldInfo(QByteArrayLiteral("Timestamp"), sortInfo)});

	iprm::CParamsSet paramsSet;
	paramsSet.SetEditableParameter("TicketId", &ticketIdParam);
	paramsSet.SetEditableParameter(QByteArrayLiteral("ComplexFilter"), &sortFilter);

	istd::TDelPtr<imtbase::IObjectCollectionIterator> iteratorPtr(
				m_ticketActionCollectionCompPtr->CreateObjectCollectionIterator(QByteArray(), 0, -1, &paramsSet));
	if (!iteratorPtr.IsValid()){
		errorMessage = QStringLiteral("Unable to read ticket history");
		return response;
	}

	QList<sdl::V1_0::imtdesk::CTicketHistoryItem> itemList;
	while (iteratorPtr->Next()){
		imtbase::IObjectCollection::DataPtr actionDataPtr;
		if (!iteratorPtr->GetObjectData(actionDataPtr)){
			continue;
		}

		const imtdesk::ITicketAction* actionPtr = dynamic_cast<const imtdesk::ITicketAction*>(actionDataPtr.GetPtr());
		if (actionPtr == nullptr){
			continue;
		}

		const imtauth::IUserRecentAction::UserInfo userInfo = actionPtr->GetUserInfo();
		const imtauth::IUserRecentAction::ActionTypeInfo actionTypeInfo = actionPtr->GetActionTypeInfo();

		sdl::V1_0::imtdesk::CTicketHistoryItem item;
		item.id = iteratorPtr->GetObjectId();
		item.userId = userInfo.id;
		item.userName = userInfo.name;
		item.actionTypeId = QString::fromUtf8(actionTypeInfo.id);
		item.actionName = actionTypeInfo.name;
		item.description = actionTypeInfo.description;
		item.timestamp = actionPtr->GetTimestamp().toString(Qt::ISODateWithMs);
		itemList << item;
	}

	response.items.Emplace().FromList(itemList);

	return response;
}


sdl::V1_0::imtdesk::CAddTicketResultPayload CTicketCollectionDocumentServiceComp::OnAddTicketResult(
			const sdl::V1_0::imtdesk::CAddTicketResultGqlRequest& addTicketResultRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtdesk::CAddTicketResultPayload response;
	response.success = false;

	if (!m_ticketCollectionCompPtr.IsValid() || !m_ticketActionCollectionCompPtr.IsValid() || !m_ticketActionFactCompPtr.IsValid()){
		errorMessage = QStringLiteral("Ticket history is not configured");
		return response;
	}

	sdl::V1_0::imtdesk::AddTicketResultRequestArguments arguments = addTicketResultRequest.GetRequestedArguments();
	QByteArray ticketId;
	if (arguments.input->ticketId){
		ticketId = *arguments.input->ticketId;
	}

	QString content;
	if (arguments.input->content){
		content = (*arguments.input->content).trimmed();
	}

	if (ticketId.isEmpty() || content.isEmpty()){
		errorMessage = QStringLiteral("Ticket ID and result text are required");
		return response;
	}

	imtbase::IObjectCollection::DataPtr ticketDataPtr;
	imtdesk::ISupportTicket* ticketPtr = nullptr;
	if (m_ticketCollectionCompPtr->GetObjectData(ticketId, ticketDataPtr)){
		ticketPtr = dynamic_cast<imtdesk::ISupportTicket*>(ticketDataPtr.GetPtr());
	}

	if (ticketPtr == nullptr){
		errorMessage = QStringLiteral("Ticket not found");
		return response;
	}

	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	if (!CanEditTicket(contextPtr, ticketPtr)){
		errorMessage = QStringLiteral("Permission denied: you cannot edit this ticket");
		return response;
	}

	const QByteArray userId = (contextPtr != nullptr) ? contextPtr->GetUserId() : QByteArray();

	if (arguments.input->workflowStatus){
		const TicketHistorySnapshot historyBefore = TakeHistorySnapshot(*ticketPtr);
		const imtdesk::ISupportTicket::WorkflowStatus newStatus = imtdeskgql::GetWorkflowStatusFromSdlType(*arguments.input->workflowStatus);
		if (newStatus != ticketPtr->GetWorkflowStatus()){
			imtdeskgql::ApplyWorkflowStatus(*ticketPtr, newStatus, QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
			if (!m_ticketCollectionCompPtr->SetObjectData(ticketId, *ticketPtr)){
				errorMessage = QStringLiteral("Unable to update ticket status");
				return response;
			}

			RecordTicketChanges(historyBefore, *ticketPtr, userId);
		}
	}

	RecordTicketAction(ticketId, userId, imtdesk::ITicketAction::s_resultActionTypeId, WorkflowStatusName(ticketPtr->GetWorkflowStatus()), content);

	response.success = true;
	response.workflowStatus = imtdeskgql::GetSdlTypeFromWorkflowStatus(ticketPtr->GetWorkflowStatus());
	response.status = imtdeskgql::GetSdlTypeFromStatusType(ticketPtr->GetStatus());
	response.stateReason = imtdeskgql::GetSdlTypeFromStateReason(ticketPtr->GetStateReason());

	return response;
}


sdl::V1_0::imtdesk::CAssignTicketPayload CTicketCollectionDocumentServiceComp::OnAssignTicket(
			const sdl::V1_0::imtdesk::CAssignTicketGqlRequest& assignTicketRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtdesk::CAssignTicketPayload response;
	response.success = false;

	if (!m_ticketCollectionCompPtr.IsValid()){
		errorMessage = QStringLiteral("Ticket collection is not configured");
		return response;
	}

	// The assignment permission, if given, replaces the dispatch permission here: the dispatch queue and the
	// assignment of tickets to other users may be granted separately
	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	const QByteArray assignPermissionId = GetAssignPermissionId();
	const QByteArray dispatchPermissionId = m_dispatchPermissionIdAttrPtr.IsValid() ? *m_dispatchPermissionIdAttrPtr : QByteArray();
	const bool canAssign = !assignPermissionId.isEmpty()
				? CanAssignOthers(contextPtr, assignPermissionId)
				: CanDispatchTickets(contextPtr, dispatchPermissionId);
	if (!canAssign){
		errorMessage = QStringLiteral("Permission denied: you are not allowed to assign tickets to other users");
		return response;
	}

	sdl::V1_0::imtdesk::AssignTicketRequestArguments arguments = assignTicketRequest.GetRequestedArguments();
	const QByteArray ticketId = (arguments.input && arguments.input->ticketId) ? *arguments.input->ticketId : QByteArray();

	imtbase::IObjectCollection::DataPtr ticketDataPtr;
	imtdesk::ISupportTicket* ticketPtr = nullptr;
	if (!ticketId.isEmpty() && m_ticketCollectionCompPtr->GetObjectData(ticketId, ticketDataPtr)){
		ticketPtr = dynamic_cast<imtdesk::ISupportTicket*>(ticketDataPtr.GetPtr());
	}

	if (ticketPtr == nullptr){
		errorMessage = QStringLiteral("Ticket not found");
		return response;
	}

	// Setting the schedule needs a permission of its own, if one is given
	const bool scheduleChanged = (arguments.input->startDate && *arguments.input->startDate != ticketPtr->GetStartDate())
				|| (arguments.input->dueDate && *arguments.input->dueDate != ticketPtr->GetDueDate());
	if (scheduleChanged && !CanScheduleTickets(contextPtr, GetSchedulePermissionId())){
		errorMessage = QStringLiteral("Permission denied: you are not allowed to set the schedule of tickets");
		return response;
	}

	const TicketHistorySnapshot historyBefore = TakeHistorySnapshot(*ticketPtr);
	const QString nowUtc = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);

	if (arguments.input->assigneeIds){
		ticketPtr->SetAssigneeIds(arguments.input->assigneeIds->ToList());
	}

	if (arguments.input->startDate){
		ticketPtr->SetStartDate(*arguments.input->startDate);
	}

	if (arguments.input->dueDate){
		ticketPtr->SetDueDate(*arguments.input->dueDate);
	}

	if (arguments.input->priority){
		ticketPtr->SetPriority(imtdeskgql::GetPriorityTypeFromSdlType(*arguments.input->priority));
	}

	if (arguments.input->workflowStatus){
		imtdeskgql::ApplyWorkflowStatus(*ticketPtr, imtdeskgql::GetWorkflowStatusFromSdlType(*arguments.input->workflowStatus), nowUtc);
	}
	else if (!ticketPtr->GetAssigneeIds().isEmpty()
				&& (ticketPtr->GetWorkflowStatus() == imtdesk::ISupportTicket::WS_NEW || ticketPtr->GetWorkflowStatus() == imtdesk::ISupportTicket::WS_TRIAGED)){
		imtdeskgql::ApplyWorkflowStatus(*ticketPtr, imtdesk::ISupportTicket::WS_ASSIGNED, nowUtc);
	}

	if (!m_ticketCollectionCompPtr->SetObjectData(ticketId, *ticketPtr)){
		errorMessage = QStringLiteral("Unable to update the ticket");
		return response;
	}

	RecordTicketChanges(historyBefore, *ticketPtr, (contextPtr != nullptr) ? contextPtr->GetUserId() : QByteArray());

	// The ticket is saved first: planning the tasks follows the saved assignees and can be repeated
	if ((arguments.input->assigneeIds || scheduleChanged)
				&& !SyncTicketTasks(*ticketPtr, (contextPtr != nullptr) ? contextPtr->GetUserId() : QByteArray(), scheduleChanged, errorMessage)){
		return response;
	}

	response.success = true;
	response.workflowStatus = imtdeskgql::GetSdlTypeFromWorkflowStatus(ticketPtr->GetWorkflowStatus());

	return response;
}


// reimplemented (imtdoc::IDocumentServiceEventHandler)

bool CTicketCollectionDocumentServiceComp::ProcessEvent(imtdoc::CEventBase* eventPtr)
{
	imtdoc::CDocumentSavedEvent* savedEventPtr = dynamic_cast<imtdoc::CDocumentSavedEvent*>(eventPtr);
	if (savedEventPtr != nullptr){
		QByteArray documentId = savedEventPtr->GetDocumentId();
		QByteArray workspaceId = savedEventPtr->GetWorkspaceId();
		QByteArray objectId = imtdoc::SourceRefToObjectId(savedEventPtr->GetDocumentSourceRef());

		imtbase::IObjectCollection::DataPtr collectionDataPtr;
		const imtdesk::ISupportTicket* dbTicketPtr = nullptr;
		if (m_ticketCollectionCompPtr->GetObjectData(objectId, collectionDataPtr)){
			dbTicketPtr = dynamic_cast<const imtdesk::ISupportTicket*>(collectionDataPtr.GetPtr());
		}

		istd::IChangeableSharedPtr documentPtr;
		imtdesk::ISupportTicket* documentTicketPtr = nullptr;
		if (m_documentManagerCompPtr->GetDocumentData(workspaceId, documentId, documentPtr) == imtdoc::IDocumentService::OS_OK){
			documentTicketPtr = dynamic_cast<imtdesk::ISupportTicket*>(documentPtr.GetPtr());
		}

		if (dbTicketPtr != nullptr && documentTicketPtr != nullptr){
			if (documentTicketPtr->GetNumber() == 0){
				documentTicketPtr->SetId(dbTicketPtr->GetId());
				documentTicketPtr->SetNumber(dbTicketPtr->GetNumber());
				documentTicketPtr->SetUpdatedAt(dbTicketPtr->GetUpdatedAt());
				documentTicketPtr->SetCreatedAt(dbTicketPtr->GetCreatedAt());

				// Create a Conversation now that the ticket has been saved and assigned a number
				if (documentTicketPtr->GetConversationId().isEmpty() && m_chatServiceCompPtr.IsValid()){
					QByteArray convId = m_chatServiceCompPtr->CreateConversation(
								documentTicketPtr->GetTitle(),
								imtchat::IConversation::CT_SUPPORT,
								QByteArrayList());
					if (!convId.isEmpty()){
						documentTicketPtr->SetConversationId(convId);
					}
				}
	
				m_documentManagerCompPtr->SetDocumentData(workspaceId, documentId, *documentPtr);

				imtdoc::IDocumentService::TaskParams saveParams;
				saveParams.workspaceId = workspaceId;
				saveParams.documentId = documentId;
				QByteArray saveTaskId = m_documentManagerCompPtr->BeginDocumentTask(imtdoc::IDocumentService::TT_SAVE, saveParams);
				m_documentManagerCompPtr->WaitForTaskFinished(saveTaskId);

				RecordTicketAction(
							documentTicketPtr->GetId(),
							documentTicketPtr->GetReporterId(),
							imtauth::IUserRecentAction::s_createActionTypeId,
							WorkflowStatusName(documentTicketPtr->GetWorkflowStatus()),
							documentTicketPtr->GetTitle());

				// A ticket created with assignees gets their tasks
				QString taskError;
				if (!documentTicketPtr->GetAssigneeIds().isEmpty() && !SyncTicketTasks(*documentTicketPtr, documentTicketPtr->GetReporterId(), true, taskError)){
					SendErrorMessage(0, QStringLiteral("Tasks of the new ticket '%1' could not be planned: %2")
								.arg(QString::fromUtf8(documentTicketPtr->GetId()), taskError));
				}
			}
		}
	}

	return true;
}


// private methods

CTicketCollectionDocumentServiceComp::TicketHistorySnapshot CTicketCollectionDocumentServiceComp::TakeHistorySnapshot(const imtdesk::ISupportTicket& ticket)
{
	TicketHistorySnapshot snapshot;
	snapshot.workflowStatus = ticket.GetWorkflowStatus();
	snapshot.assigneeIds = ticket.GetAssigneeIds();
	snapshot.startDate = ticket.GetStartDate();
	snapshot.dueDate = ticket.GetDueDate();
	snapshot.priority = ticket.GetPriority();

	return snapshot;
}


void CTicketCollectionDocumentServiceComp::RecordTicketChanges(
			const TicketHistorySnapshot& before,
			const imtdesk::ISupportTicket& after,
			const QByteArray& userId) const
{
	const QByteArray ticketId = after.GetId();
	if (ticketId.isEmpty()){
		return;
	}

	if (before.workflowStatus != after.GetWorkflowStatus()){
		RecordTicketAction(
					ticketId,
					userId,
					imtdesk::ITicketAction::s_statusChangedActionTypeId,
					WorkflowStatusName(after.GetWorkflowStatus()),
					QStringLiteral("%1 -> %2").arg(WorkflowStatusName(before.workflowStatus), WorkflowStatusName(after.GetWorkflowStatus())));
	}

	if (before.assigneeIds != after.GetAssigneeIds()){
		QStringList assigneeNames;
		for (const QByteArray& assigneeId : after.GetAssigneeIds()){
			assigneeNames << GetUserDisplayName(assigneeId);
		}

		RecordTicketAction(
					ticketId,
					userId,
					imtdesk::ITicketAction::s_assignedActionTypeId,
					QString(),
					assigneeNames.join(QStringLiteral(", ")));
	}

	if (before.startDate != after.GetStartDate() || before.dueDate != after.GetDueDate()){
		RecordTicketAction(
					ticketId,
					userId,
					imtdesk::ITicketAction::s_scheduleChangedActionTypeId,
					QString(),
					QStringLiteral("%1 - %2").arg(after.GetStartDate(), after.GetDueDate()));
	}

	if (before.priority != after.GetPriority()){
		RecordTicketAction(
					ticketId,
					userId,
					imtdesk::ITicketAction::s_priorityChangedActionTypeId,
					PriorityName(after.GetPriority()),
					QStringLiteral("%1 -> %2").arg(PriorityName(before.priority), PriorityName(after.GetPriority())));
	}
}


void CTicketCollectionDocumentServiceComp::RecordTicketAction(
			const QByteArray& ticketId,
			const QByteArray& userId,
			const QByteArray& actionTypeId,
			const QString& actionName,
			const QString& description) const
{
	if (!m_ticketActionCollectionCompPtr.IsValid() || !m_ticketActionFactCompPtr.IsValid() || ticketId.isEmpty()){
		return;
	}

	istd::TUniqueInterfacePtr<imtdesk::ITicketAction> actionPtr = m_ticketActionFactCompPtr.CreateInstance();
	if (!actionPtr.IsValid()){
		return;
	}

	actionPtr->SetTicketId(ticketId);
	actionPtr->SetUserInfo(imtauth::IUserRecentAction::UserInfo(userId, GetUserDisplayName(userId)));
	actionPtr->SetActionTypeInfo(imtauth::IUserRecentAction::ActionTypeInfo(actionTypeId, actionName, description));
	actionPtr->SetTimestamp(QDateTime::currentDateTimeUtc());

	if (m_ticketActionCollectionCompPtr->InsertNewObject("TicketAction", QString(), QString(), actionPtr.GetPtr()).isEmpty()){
		SendWarningMessage(0, QStringLiteral("Unable to record '%1' action for ticket '%2'").arg(QString::fromUtf8(actionTypeId), QString::fromUtf8(ticketId)));
	}
}


QString CTicketCollectionDocumentServiceComp::GetUserDisplayName(const QByteArray& userId) const
{
	if (userId.isEmpty() || !m_userCollectionCompPtr.IsValid()){
		return QString();
	}

	return imtauth::GetUserName(*m_userCollectionCompPtr, userId);
}


QByteArray CTicketCollectionDocumentServiceComp::GetViewAllPermissionId() const
{
	return m_viewAllPermissionIdAttrPtr.IsValid() ? *m_viewAllPermissionIdAttrPtr : QByteArray();
}


QByteArray CTicketCollectionDocumentServiceComp::GetAssignPermissionId() const
{
	return m_assignPermissionIdAttrPtr.IsValid() ? *m_assignPermissionIdAttrPtr : QByteArray();
}


QByteArray CTicketCollectionDocumentServiceComp::GetSchedulePermissionId() const
{
	return m_schedulePermissionIdAttrPtr.IsValid() ? *m_schedulePermissionIdAttrPtr : QByteArray();
}


bool CTicketCollectionDocumentServiceComp::SyncTicketTasks(
			const imtdesk::ISupportTicket& ticket,
			const QByteArray& userId,
			bool applySchedule,
			QString& errorMessage) const
{
	if (!m_taskCollectionCompPtr.IsValid()){
		return true;
	}

	const TaskCreator createTask = [this](){
		return m_taskFactCompPtr.IsValid() ? m_taskFactCompPtr.CreateInstance() : imtdesk::ITaskUniquePtr();
	};

	return SyncTasksWithTicketAssignees(*m_taskCollectionCompPtr, createTask, ticket, userId, applySchedule, errorMessage);
}


} // namespace imtdeskgql
