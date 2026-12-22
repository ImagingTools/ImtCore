// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imttaggql/CTagAssignmentControllerComp.h>


// ACF includes
#include <istd/TDelPtr.h>

// ImtCore includes
#include <imtauthgql/imtauthgql.h>
#include <imtservergql/DocumentSharing.h>
#include <imttag/CTagOperationContext.h>
#include <imttag/ITag.h>
#include <imttaggql/imttaggql.h>
#include <GeneratedFiles/imttagsdl/SDL/1.0/CPP/Tags.h>


namespace imttaggql
{


// protected methods

// reimplemented (sdl::V1_0::imttag::CTagsGqlHandlerCompBase)

sdl::V1_0::imttag::CEntityTagsPayload CTagAssignmentControllerComp::OnEntityTagsGet(
			const sdl::V1_0::imttag::CEntityTagsGetGqlRequest& entityTagsGetRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imttag::CEntityTagsPayload response;

	const sdl::V1_0::imttag::EntityTagsGetRequestArguments arguments = entityTagsGetRequest.GetRequestedArguments();
	if (!arguments.input || !arguments.input->entityType){
		errorMessage = QStringLiteral("Entity type is missing");

		return response;
	}

	const QString entityType = *arguments.input->entityType;
	const QByteArrayList entityIds = arguments.input->entityIds ? arguments.input->entityIds->ToList() : QByteArrayList();

	if (!m_assignmentManagerCompPtr->IsTaggableEntityType(entityType.toUtf8())){
		errorMessage = QStringLiteral("Entity type '%1' is not taggable").arg(entityType);

		return response;
	}

	imttag::CTagOperationContext operationContext;
	InitTagOperationContext(gqlRequest, QString(), operationContext);

	const imttag::ITagAssignmentManager::EntityTagIds entityTagIds = m_assignmentManagerCompPtr->GetTagIds(entityType.toUtf8(), entityIds, &operationContext);

	QMap<QByteArray, sdl::V1_0::imttag::CTagData> tagCache;
	QList<sdl::V1_0::imttag::CEntityTags> items;
	for (auto entityIter = entityTagIds.cbegin(); entityIter != entityTagIds.cend(); ++entityIter){
		QList<sdl::V1_0::imttag::CTagData> tags;
		for (const QByteArray& tagId : entityIter.value()){
			if (!tagCache.contains(tagId)){
				imtbase::IObjectCollection::DataPtr dataPtr;
				const imttag::ITag* tagPtr = nullptr;
				if (m_tagCollectionCompPtr->GetObjectData(tagId, dataPtr)){
					tagPtr = dynamic_cast<const imttag::ITag*>(dataPtr.GetPtr());
				}

				if (tagPtr == nullptr){
					continue;
				}

				sdl::V1_0::imttag::CTagData tagData;
				tagData.id = tagId;
				tagData.name = tagPtr->GetName();
				tagData.color = tagPtr->GetColor();
				tagData.description = tagPtr->GetDescription();
				tagData.isSystem = tagPtr->IsSystem();

				tagCache[tagId] = tagData;
			}

			tags << tagCache[tagId];
		}

		sdl::V1_0::imttag::CEntityTags entityTags;
		entityTags.entityId = entityIter.key();
		entityTags.tags.Emplace().FromList(tags);

		items << entityTags;
	}

	response.entityType = entityType;
	response.items.Emplace().FromList(items);

	return response;
}


sdl::V1_0::imttag::CEntityTagsChangedPayload CTagAssignmentControllerComp::OnEntityTagsAdd(
			const sdl::V1_0::imttag::CEntityTagsAddGqlRequest& entityTagsAddRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	const sdl::V1_0::imttag::EntityTagsAddRequestArguments arguments = entityTagsAddRequest.GetRequestedArguments();
	if (!arguments.input){
		errorMessage = QStringLiteral("Input is missing");

		return sdl::V1_0::imttag::CEntityTagsChangedPayload();
	}

	return ChangeTags(CM_ADD, *arguments.input, gqlRequest, errorMessage);
}


sdl::V1_0::imttag::CEntityTagsChangedPayload CTagAssignmentControllerComp::OnEntityTagRemove(
			const sdl::V1_0::imttag::CEntityTagRemoveGqlRequest& entityTagRemoveRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	const sdl::V1_0::imttag::EntityTagRemoveRequestArguments arguments = entityTagRemoveRequest.GetRequestedArguments();
	if (!arguments.input){
		errorMessage = QStringLiteral("Input is missing");

		return sdl::V1_0::imttag::CEntityTagsChangedPayload();
	}

	return ChangeTags(CM_REMOVE, *arguments.input, gqlRequest, errorMessage);
}


// private methods

sdl::V1_0::imttag::CEntityTagsChangedPayload CTagAssignmentControllerComp::ChangeTags(
			ChangeMode mode,
			const sdl::V1_0::imttag::CEntityTagsChangeInput& input,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	if (!input.entityType){
		errorMessage = QStringLiteral("Entity type is missing");

		return sdl::V1_0::imttag::CEntityTagsChangedPayload();
	}

	const QString entityType = *input.entityType;
	const QByteArrayList entityIds = input.entityIds ? input.entityIds->ToList() : QByteArrayList();
	const QByteArrayList tagIds = input.tagIds ? input.tagIds->ToList() : QByteArrayList();

	imttag::CTagOperationContext operationContext;
	InitTagOperationContext(gqlRequest, QStringLiteral("ChangeTags"), operationContext);

	imttag::ITagAssignmentManager::EntityTagChanges changes;
	bool isDone = false;
	switch (mode){
	case CM_ADD:
		isDone = m_assignmentManagerCompPtr->AddTags(entityType.toUtf8(), entityIds, tagIds, &operationContext, &changes, &errorMessage);
		break;

	case CM_REMOVE:
		isDone = m_assignmentManagerCompPtr->RemoveTags(entityType.toUtf8(), entityIds, tagIds, &operationContext, &changes, &errorMessage);
		break;
	}

	if (!isDone){
		return sdl::V1_0::imttag::CEntityTagsChangedPayload();
	}

	return CreateChangedPayload(entityType, changes);
}


void CTagAssignmentControllerComp::InitTagOperationContext(
			const ::imtgql::CGqlRequest& gqlRequest,
			const QString& description,
			imttag::CTagOperationContext& operationContext) const
{
	InitOperationContext(gqlRequest, description, operationContext);

	istd::TDelPtr<imtauth::CTenantFilterParam> tenantFilterPtr(imtauthgql::CreateTenantFilterParam(gqlRequest));
	if (!tenantFilterPtr.IsValid()){
		return;
	}

	// The documents shared with the tenant are seen as in the collection lists: for the groups of the user and under the shares in force
	imtservergql::SetEffectiveShares(*tenantFilterPtr, m_documentShareManagerCompPtr.IsValid() ? m_documentShareManagerCompPtr.GetPtr() : nullptr);

	operationContext.SetTenantFilter(tenantFilterPtr.GetPtr());
}


sdl::V1_0::imttag::CEntityTagsChangedPayload CTagAssignmentControllerComp::CreateChangedPayload(
			const QString& entityType,
			const imttag::ITagAssignmentManager::EntityTagChanges& changes)
{
	sdl::V1_0::imttag::CEntityTagsChangedPayload response;
	response.entityType = entityType;

	QList<sdl::V1_0::imttag::CEntityTagChange> changeList;
	for (const imttag::ITagAssignmentManager::EntityTagChange& change : changes){
		sdl::V1_0::imttag::CEntityTagChange changeRepresentation;
		changeRepresentation.entityId = change.entityId;
		changeRepresentation.addedTagIds.Emplace().FromList(change.addedTagIds);
		changeRepresentation.removedTagIds.Emplace().FromList(change.removedTagIds);

		changeList << changeRepresentation;
	}

	response.changes.Emplace().FromList(changeList);

	return response;
}


} // namespace imttaggql


