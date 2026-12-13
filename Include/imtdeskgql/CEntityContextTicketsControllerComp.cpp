// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdeskgql/CEntityContextTicketsControllerComp.h>

// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QMetaEnum>
#include <QtCore/QUuid>
#include <QtCore/QtGlobal>

// STL includes
#include <algorithm>

// ACF includes
#include <istd/TDelPtr.h>

// ImtCore includes
#include <GeneratedFiles/imtdesksdl/SDL/1.0/CPP/ImtDesk.h>
#include <imtauth/imtauth.h>
#include <imtdeskgql/imtdeskgql.h>
#include <imtdeskgql/TicketPermissions.h>
#include <imtbase/IObjectCollectionIterator.h>
#include <imtgql/IGqlContext.h>
#include <imtchat/IConversation.h>


namespace
{


bool TicketHasEntityContext(
			const imtdesk::ISupportTicket* ticketPtr,
			const imtdesk::IEntityReferenceStorage* entityReferenceStoragePtr,
			const QString& entityType,
			const QByteArray& entityId)
{
	if (ticketPtr == nullptr || entityReferenceStoragePtr == nullptr){
		return false;
	}

	const QByteArrayList entityReferenceIds = ticketPtr->GetEntityReferences();
	for (const QByteArray& refId : entityReferenceIds){
		QString refType;
		QByteArray refEntityId;
		QString displayName;
		QString entityUrl;
		if (!entityReferenceStoragePtr->GetEntityReference(refId, refType, refEntityId, displayName, entityUrl)){
			continue;
		}

		if (refType == entityType && refEntityId == entityId){
			return true;
		}
	}

	return false;
}


/**
 * Renders a Q_ENUM_NS value as its key ("Open", "Closed", ...), which is both
 * what the wire format carries and what the user sees on the ticket badge.
 */
template <typename EnumType>
QString EnumKeyString(EnumType value)
{
	const char* keyPtr = QMetaEnum::fromType<EnumType>().valueToKey(static_cast<int>(value));

	return (keyPtr != nullptr) ? QString::fromLatin1(keyPtr) : QString();
}


/**
 * Case-insensitive "contains" over the fields a ticket row actually shows, so
 * what the user types matches what the user sees. An empty filter matches
 * everything.
 */
bool MatchesTicketFilter(const sdl::V1_0::imtdesk::CTicketItemData& itemData, const QString& filterText)
{
	if (filterText.isEmpty()){
		return true;
	}

	if (itemData.title && itemData.title->contains(filterText, Qt::CaseInsensitive)){
		return true;
	}
	if (itemData.assignee && itemData.assignee->contains(filterText, Qt::CaseInsensitive)){
		return true;
	}
	if (itemData.number && QString::number(*itemData.number).contains(filterText)){
		return true;
	}
	if (itemData.status && EnumKeyString(*itemData.status).contains(filterText, Qt::CaseInsensitive)){
		return true;
	}
	if (itemData.priority && EnumKeyString(*itemData.priority).contains(filterText, Qt::CaseInsensitive)){
		return true;
	}

	return false;
}


} // namespace


namespace imtdeskgql
{


sdl::V1_0::imtdesk::CEntityContextTicketsPayload CEntityContextTicketsControllerComp::OnEntityContextTickets(
			const sdl::V1_0::imtdesk::CEntityContextTicketsGqlRequest& entityContextTicketsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtdesk::CEntityContextTicketsPayload response;

	if (!m_ticketCollectionCompPtr.IsValid() || !m_entityReferenceStorageCompPtr.IsValid()){
		errorMessage = QStringLiteral("Ticket collection is not configured");
		return response;
	}

	sdl::V1_0::imtdesk::EntityContextTicketsRequestArguments arguments = entityContextTicketsRequest.GetRequestedArguments();
	QString entityType;
	if (arguments.input->entityType){
		entityType = *arguments.input->entityType;
	}

	QByteArray entityId;
	if (arguments.input->entityId){
		entityId = *arguments.input->entityId;
	}

	if (entityType.isEmpty() || entityId.isEmpty()){
		errorMessage = QStringLiteral("Entity context is empty");
		return response;
	}

	int offset = 0;
	int count = 250;
	QString filterText;
	if (arguments.input->viewParams){
		const auto& viewParams = *arguments.input->viewParams;
		if (viewParams.offset){
			offset = qMax(0, *viewParams.offset);
		}
		if (viewParams.count){
			count = qMax(1, *viewParams.count);
		}
		if (viewParams.filterModel){
			const auto& filterModel = *viewParams.filterModel;
			if (filterModel.textFilter && filterModel.textFilter->text){
				filterText = *filterModel.textFilter->text;
			}
		}
	}

	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	istd::TDelPtr<imtbase::IObjectCollectionIterator> iteratorPtr(
				m_ticketCollectionCompPtr->CreateObjectCollectionIterator(QByteArray(), 0, -1, nullptr));
	if (!iteratorPtr.IsValid()){
		errorMessage = QStringLiteral("Unable to iterate tickets");
		return response;
	}

	QList<sdl::V1_0::imtdesk::CTicketItemData> itemList;
	int matchedCount = 0;
	while (iteratorPtr->Next()){
		imtbase::IObjectCollection::DataPtr dataPtr;
		if (!iteratorPtr->GetObjectData(dataPtr)){
			continue;
		}

		const imtdesk::ISupportTicket* ticketPtr = dynamic_cast<const imtdesk::ISupportTicket*>(dataPtr.GetPtr());
		if (ticketPtr == nullptr){
			continue;
		}

		if (!HasTicketVisibility(
					contextPtr,
					ticketPtr,
					m_userCollectionCompPtr.GetPtr(),
					m_userGroupInfoProviderCompPtr.GetPtr(),
					m_viewAllPermissionIdAttrPtr.IsValid() ? *m_viewAllPermissionIdAttrPtr : QByteArray())){
			continue;
		}

		if (!TicketHasEntityContext(ticketPtr, m_entityReferenceStorageCompPtr.GetPtr(), entityType, entityId)){
			continue;
		}

		sdl::V1_0::imtdesk::CTicketItemData itemData;
		itemData.id = ticketPtr->GetId();
		itemData.typeId = iteratorPtr->GetObjectTypeId();
		itemData.number = ticketPtr->GetNumber();
		itemData.title = ticketPtr->GetTitle();
		itemData.status = imtdeskgql::GetSdlTypeFromStatusType(ticketPtr->GetStatus());
		itemData.priority = imtdeskgql::GetSdlTypeFromPriorityType(ticketPtr->GetPriority());
		itemData.createdAt = ticketPtr->GetCreatedAt();
		itemData.workflowStatus = imtdeskgql::GetSdlTypeFromWorkflowStatus(ticketPtr->GetWorkflowStatus());
		itemData.startDate = ticketPtr->GetStartDate();
		itemData.dueDate = ticketPtr->GetDueDate();
		itemData.sourceKind = imtdeskgql::GetSdlTypeFromSourceKind(ticketPtr->GetSourceKind());

		QStringList assigneeNames;
		for (const QByteArray& assigneeId : ticketPtr->GetAssigneeIds()){
			assigneeNames << imtauth::GetUserName(*m_userCollectionCompPtr, assigneeId);
		}
		itemData.assignee = assigneeNames.join(';');

		if (!MatchesTicketFilter(itemData, filterText)){
			continue;
		}

		// Keep counting past the end of the requested page: totalCount has to
		// describe the whole match set, not the slice being returned.
		const int matchIndex = matchedCount;
		++matchedCount;

		if (matchIndex < offset){
			continue;
		}
		if (count >= 0 && itemList.size() >= count){
			continue;
		}

		itemList << itemData;
	}

	response.totalCount = matchedCount;

	if (!itemList.isEmpty()){
		response.items.Emplace().FromList(itemList);
	}

	return response;
}


sdl::V1_0::imtdesk::CCreateEntityContextTicketPayload CEntityContextTicketsControllerComp::OnCreateEntityContextTicket(
			const sdl::V1_0::imtdesk::CCreateEntityContextTicketGqlRequest& createEntityContextTicketRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtdesk::CCreateEntityContextTicketPayload response;

	if (!m_ticketCollectionCompPtr.IsValid() || !m_ticketFactCompPtr.IsValid() || !m_entityReferenceStorageCompPtr.IsValid()){
		errorMessage = QStringLiteral("Ticket creation dependencies are not configured");
		return response;
	}

	sdl::V1_0::imtdesk::CreateEntityContextTicketRequestArguments arguments = createEntityContextTicketRequest.GetRequestedArguments();
	QString entityType;
	if (arguments.input->entityType){
		entityType = *arguments.input->entityType;
	}

	QByteArray entityId;
	if (arguments.input->entityId){
		entityId = *arguments.input->entityId;
	}

	QString title;
	if (arguments.input->title){
		title = *arguments.input->title;
	}

	QString description;
	if (arguments.input->description){
		description = *arguments.input->description;
	}

	QString entityDisplayName = QString::fromUtf8(entityId);
	if (arguments.input->entityDisplayName && !arguments.input->entityDisplayName->isEmpty()){
		entityDisplayName = *arguments.input->entityDisplayName;
	}

	if (entityType.isEmpty() || entityId.isEmpty() || title.trimmed().isEmpty()){
		errorMessage = QStringLiteral("Entity context and title are required");
		return response;
	}

	istd::TUniqueInterfacePtr<imtdesk::ISupportTicket> ticketPtr = m_ticketFactCompPtr.CreateInstance();
	if (!ticketPtr.IsValid()){
		errorMessage = QStringLiteral("Unable to create ticket instance");
		return response;
	}

	const QByteArray ticketId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	ticketPtr->SetId(ticketId);
	ticketPtr->SetTitle(title.trimmed());
	ticketPtr->SetDescription(description.trimmed());
	ticketPtr->SetTicketType(arguments.input->ticketType
				? imtdeskgql::GetTicketTypeFromSdlType(*arguments.input->ticketType)
				: imtdesk::ISupportTicket::TT_SUPPORT_REQUEST);
	ticketPtr->SetStatus(imtdesk::ISupportTicket::TS_OPEN);
	ticketPtr->SetStateReason(imtdesk::ISupportTicket::SR_NONE);
	ticketPtr->SetPriority(imtdesk::ISupportTicket::TP_MEDIUM);
	ticketPtr->SetAssigneeIds(QByteArrayList());

	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	if (contextPtr != nullptr){
		ticketPtr->SetReporterId(contextPtr->GetUserId());
	}
	imtdeskgql::ApplyTicketSource(*ticketPtr, contextPtr);
	imtdeskgql::ApplyDefaultSchedule(*ticketPtr);

	// The client knows how its entity is opened; without that the link falls back to "<type>/<id>".
	QString entityUrl;
	if (arguments.input->entityUrl){
		entityUrl = arguments.input->entityUrl->trimmed();
	}
	if (entityUrl.isEmpty()){
		entityUrl = QStringLiteral("%1/%2").arg(entityType, QString::fromUtf8(entityId));
	}
	const QByteArray entityReferenceId = m_entityReferenceStorageCompPtr->CreateEntityReference(
				entityType, entityId, entityDisplayName, entityUrl);
	if (!entityReferenceId.isEmpty()){
		ticketPtr->SetEntityReferences(QByteArrayList() << entityReferenceId);
	}

	const QByteArray createdId = m_ticketCollectionCompPtr->InsertNewObject(
				"Ticket", "", "", ticketPtr.GetPtr(), ticketId);
	if (createdId.isEmpty()){
		errorMessage = QStringLiteral("Unable to create ticket");
		return response;
	}

	// The collection numbers the ticket on insert; the reporter is told that number.
	int ticketNumber = 0;

	// Create a conversation for the new ticket so messaging works
	if (m_chatServiceCompPtr.IsValid()){
		QByteArray convId = m_chatServiceCompPtr->CreateConversation(
					title.trimmed(),
					imtchat::IConversation::CT_SUPPORT,
					QByteArrayList());
		if (!convId.isEmpty()){
			// Re-fetch the created ticket and set the conversation ID
			imtbase::IObjectCollection::DataPtr createdDataPtr;
			if (m_ticketCollectionCompPtr->GetObjectData(ticketId, createdDataPtr)){
				imtdesk::ISupportTicket* createdTicketPtr = dynamic_cast<imtdesk::ISupportTicket*>(createdDataPtr.GetPtr());
				if (createdTicketPtr != nullptr){
					ticketNumber = createdTicketPtr->GetNumber();
					createdTicketPtr->SetConversationId(convId);
					m_ticketCollectionCompPtr->SetObjectData(ticketId, *createdTicketPtr);
				}
			}
		}
	}

	if (ticketNumber == 0){
		imtbase::IObjectCollection::DataPtr createdDataPtr;
		if (m_ticketCollectionCompPtr->GetObjectData(createdId, createdDataPtr)){
			const imtdesk::ISupportTicket* createdTicketPtr = dynamic_cast<const imtdesk::ISupportTicket*>(createdDataPtr.GetPtr());
			if (createdTicketPtr != nullptr){
				ticketNumber = createdTicketPtr->GetNumber();
			}
		}
	}

	response.id = createdId;
	if (ticketNumber > 0){
		response.number = ticketNumber;
	}

	return response;
}


sdl::V1_0::imtdesk::CMyTicketsPayload CEntityContextTicketsControllerComp::OnMyTickets(
			const sdl::V1_0::imtdesk::CMyTicketsGqlRequest& myTicketsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtdesk::CMyTicketsPayload response;

	if (!m_ticketCollectionCompPtr.IsValid()){
		errorMessage = QStringLiteral("Ticket collection is not configured");
		return response;
	}

	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	const QByteArray userId = (contextPtr != nullptr) ? contextPtr->GetUserId() : QByteArray();
	if (userId.isEmpty()){
		errorMessage = QStringLiteral("Permission denied: the caller is not authenticated");
		return response;
	}

	sdl::V1_0::imtdesk::MyTicketsRequestArguments arguments = myTicketsRequest.GetRequestedArguments();
	QDateTime rangeFrom;
	QDateTime rangeTo;
	bool includeClosed = false;
	if (arguments.input){
		if (arguments.input->from){
			rangeFrom = QDateTime::fromString(*arguments.input->from, Qt::ISODateWithMs);
		}
		if (arguments.input->to){
			rangeTo = QDateTime::fromString(*arguments.input->to, Qt::ISODateWithMs);
		}
		if (arguments.input->includeClosed){
			includeClosed = *arguments.input->includeClosed;
		}
	}
	const bool hasRange = rangeFrom.isValid() || rangeTo.isValid();

	istd::TDelPtr<imtbase::IObjectCollectionIterator> iteratorPtr(
				m_ticketCollectionCompPtr->CreateObjectCollectionIterator(QByteArray(), 0, -1, nullptr));
	if (!iteratorPtr.IsValid()){
		errorMessage = QStringLiteral("Unable to iterate tickets");
		return response;
	}

	QList<sdl::V1_0::imtdesk::CTicketItemData> itemList;
	while (iteratorPtr->Next()){
		imtbase::IObjectCollection::DataPtr dataPtr;
		if (!iteratorPtr->GetObjectData(dataPtr)){
			continue;
		}

		const imtdesk::ISupportTicket* ticketPtr = dynamic_cast<const imtdesk::ISupportTicket*>(dataPtr.GetPtr());
		if (ticketPtr == nullptr || !ticketPtr->GetAssigneeIds().contains(userId)){
			continue;
		}

		if (!includeClosed && ticketPtr->GetStatus() == imtdesk::ISupportTicket::TS_CLOSED){
			continue;
		}

		if (hasRange){
			QDateTime startDate = QDateTime::fromString(ticketPtr->GetStartDate(), Qt::ISODateWithMs);
			QDateTime dueDate = QDateTime::fromString(ticketPtr->GetDueDate(), Qt::ISODateWithMs);
			if (!startDate.isValid() && !dueDate.isValid()){
				continue;
			}
			if (!startDate.isValid()){
				startDate = dueDate;
			}
			if (!dueDate.isValid()){
				dueDate = startDate;
			}
			if ((rangeTo.isValid() && startDate > rangeTo) || (rangeFrom.isValid() && dueDate < rangeFrom)){
				continue;
			}
		}

		itemList << CreateTicketItem(*ticketPtr, iteratorPtr->GetObjectTypeId());
	}

	std::sort(itemList.begin(), itemList.end(), [](const sdl::V1_0::imtdesk::CTicketItemData& left, const sdl::V1_0::imtdesk::CTicketItemData& right){
		const QString leftDue = left.dueDate ? *left.dueDate : QString();
		const QString rightDue = right.dueDate ? *right.dueDate : QString();
		// Tickets without a due date go last.
		if (leftDue.isEmpty() != rightDue.isEmpty()){
			return !leftDue.isEmpty();
		}
		return leftDue < rightDue;
	});

	response.items.Emplace().FromList(itemList);

	return response;
}


sdl::V1_0::imtdesk::CInboxTicketsPayload CEntityContextTicketsControllerComp::OnInboxTickets(
			const sdl::V1_0::imtdesk::CInboxTicketsGqlRequest& inboxTicketsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtdesk::CInboxTicketsPayload response;

	if (!m_ticketCollectionCompPtr.IsValid()){
		errorMessage = QStringLiteral("Ticket collection is not configured");
		return response;
	}

	const QByteArray dispatchPermissionId = m_dispatchPermissionIdAttrPtr.IsValid() ? *m_dispatchPermissionIdAttrPtr : QByteArray();
	if (!CanDispatchTickets(gqlRequest.GetRequestContext(), dispatchPermissionId)){
		errorMessage = QStringLiteral("Permission denied: you are not allowed to dispatch tickets");
		return response;
	}

	sdl::V1_0::imtdesk::InboxTicketsRequestArguments arguments = inboxTicketsRequest.GetRequestedArguments();
	bool includeAssigned = false;
	bool hasSourceFilter = false;
	imtdesk::ISupportTicket::SourceKind sourceKind = imtdesk::ISupportTicket::SK_INTERNAL;
	if (arguments.input){
		if (arguments.input->includeAssigned){
			includeAssigned = *arguments.input->includeAssigned;
		}
		if (arguments.input->sourceKind){
			hasSourceFilter = true;
			sourceKind = imtdeskgql::GetSourceKindFromSdlType(*arguments.input->sourceKind);
		}
	}

	istd::TDelPtr<imtbase::IObjectCollectionIterator> iteratorPtr(
				m_ticketCollectionCompPtr->CreateObjectCollectionIterator(QByteArray(), 0, -1, nullptr));
	if (!iteratorPtr.IsValid()){
		errorMessage = QStringLiteral("Unable to iterate tickets");
		return response;
	}

	QList<sdl::V1_0::imtdesk::CTicketItemData> itemList;
	while (iteratorPtr->Next()){
		imtbase::IObjectCollection::DataPtr dataPtr;
		if (!iteratorPtr->GetObjectData(dataPtr)){
			continue;
		}

		const imtdesk::ISupportTicket* ticketPtr = dynamic_cast<const imtdesk::ISupportTicket*>(dataPtr.GetPtr());
		if (ticketPtr == nullptr || ticketPtr->GetStatus() == imtdesk::ISupportTicket::TS_CLOSED){
			continue;
		}

		const imtdesk::ISupportTicket::WorkflowStatus workflowStatus = ticketPtr->GetWorkflowStatus();
		const bool needsDispatch = workflowStatus == imtdesk::ISupportTicket::WS_NEW || workflowStatus == imtdesk::ISupportTicket::WS_TRIAGED;
		if (!needsDispatch && !includeAssigned){
			continue;
		}

		if (hasSourceFilter && ticketPtr->GetSourceKind() != sourceKind){
			continue;
		}

		itemList << CreateTicketItem(*ticketPtr, iteratorPtr->GetObjectTypeId());
	}

	// Most urgent first, then the oldest.
	std::sort(itemList.begin(), itemList.end(), [](const sdl::V1_0::imtdesk::CTicketItemData& left, const sdl::V1_0::imtdesk::CTicketItemData& right){
		const int leftPriority = left.priority ? int(*left.priority) : 0;
		const int rightPriority = right.priority ? int(*right.priority) : 0;
		if (leftPriority != rightPriority){
			return leftPriority > rightPriority;
		}
		const QString leftCreated = left.createdAt ? *left.createdAt : QString();
		const QString rightCreated = right.createdAt ? *right.createdAt : QString();
		return leftCreated < rightCreated;
	});

	response.items.Emplace().FromList(itemList);

	return response;
}


// private methods

sdl::V1_0::imtdesk::CTicketItemData CEntityContextTicketsControllerComp::CreateTicketItem(const imtdesk::ISupportTicket& ticket, const QByteArray& typeId) const
{
	sdl::V1_0::imtdesk::CTicketItemData itemData;
	itemData.id = ticket.GetId();
	itemData.typeId = typeId;
	itemData.number = ticket.GetNumber();
	itemData.title = ticket.GetTitle();
	itemData.status = imtdeskgql::GetSdlTypeFromStatusType(ticket.GetStatus());
	itemData.priority = imtdeskgql::GetSdlTypeFromPriorityType(ticket.GetPriority());
	itemData.createdAt = ticket.GetCreatedAt();
	itemData.workflowStatus = imtdeskgql::GetSdlTypeFromWorkflowStatus(ticket.GetWorkflowStatus());
	itemData.startDate = ticket.GetStartDate();
	itemData.dueDate = ticket.GetDueDate();
	itemData.sourceKind = imtdeskgql::GetSdlTypeFromSourceKind(ticket.GetSourceKind());

	QStringList assigneeNames;
	for (const QByteArray& assigneeId : ticket.GetAssigneeIds()){
		assigneeNames << (m_userCollectionCompPtr.IsValid() ? imtauth::GetUserName(*m_userCollectionCompPtr, assigneeId) : QString::fromUtf8(assigneeId));
	}
	itemData.assignee = assigneeNames.join(';');

	return itemData;
}


} // namespace imtdeskgql
