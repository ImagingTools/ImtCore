// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imttaggql/CTagCollectionControllerComp.h>


// Qt includes
#include <QtCore/QRegularExpression>
#include <QtCore/QUuid>

// ACF includes
#include <iprm/CParamsSet.h>
#include <istd/TDelPtr.h>

// ImtCore includes
#include <imtauth/CTenantFilterParam.h>
#include <imtbase/COperationContext.h>
#include <imtcol/CDocumentCollectionFilter.h>
#include <imtcol/CObjectIdFilter.h>
#include <imttag/CTagNameLookup.h>
#include <imttaggql/imttaggql.h>
#include <GeneratedFiles/imttagsdl/SDL/1.0/CPP/Tags.h>


namespace imttaggql
{


static const QString s_defaultColor = QStringLiteral("ededed");


static QJsonObject CreateNotificationResponse(const QByteArray& objectId, bool isAdded)
{
	QJsonObject dataObj;
	bool isWritten = false;
	if (isAdded){
		sdl::V1_0::imtbase::CAddedNotificationPayload response;
		response.id = objectId;
		isWritten = response.WriteToJsonObject(dataObj);
	}
	else{
		sdl::V1_0::imtbase::CUpdatedNotificationPayload response;
		response.id = objectId;
		isWritten = response.WriteToJsonObject(dataObj);
	}

	if (!isWritten){
		return QJsonObject();
	}

	QJsonObject rootObj;
	rootObj.insert(QStringLiteral("data"), dataObj);

	return rootObj;
}


// protected methods

bool CTagCollectionControllerComp::FillTagFromRepresentation(
			const sdl::V1_0::imttag::CTagData& representation,
			imttag::ITag& tag,
			QString& errorMessage) const
{
	if (representation.name){
		tag.SetName(imttag::CTagNameLookup::NormalizeName(*representation.name));
	}

	if (tag.GetName().isEmpty()){
		errorMessage = QStringLiteral("Tag name must not be empty");

		return false;
	}

	if (representation.color){
		QString color = representation.color->trimmed().toLower();
		if (color.startsWith('#')){
			color.remove(0, 1);
		}

		static const QRegularExpression colorExpression(QStringLiteral("^[0-9a-f]{6}$"));
		if (!colorExpression.match(color).hasMatch()){
			errorMessage = QStringLiteral("Tag color '%1' is not a 6-digit hex color").arg(*representation.color);

			return false;
		}

		tag.SetColor(color);
	}

	if (tag.GetColor().isEmpty()){
		tag.SetColor(s_defaultColor);
	}

	if (representation.description){
		tag.SetDescription(*representation.description);
	}

	if (representation.isSystem){
		tag.SetSystem(*representation.isSystem);
	}

	return true;
}


bool CTagCollectionControllerComp::IsTagVisible(const QByteArray& tagId, const imtgql::CGqlRequest& gqlRequest, bool includeDeleted) const
{
	if (gqlRequest.GetRequestContext() == nullptr){
		return true;
	}

	imtcol::CObjectIdFilter* objectIdFilterPtr = new imtcol::CObjectIdFilter;
	objectIdFilterPtr->SetObjectIds(QByteArrayList() << tagId);
	objectIdFilterPtr->SetConditionType(imtcol::IObjectIdFilter::CT_IN);

	imtauth::CTenantFilterParam* tenantFilterPtr = new imtauth::CTenantFilterParam;
	tenantFilterPtr->SetTenantId(GetRequestTenantId(gqlRequest));

	iprm::CParamsSet filterParams;
	filterParams.SetEditableParameter(imtcol::IObjectIdFilter::PARAM_ID, objectIdFilterPtr, true);
	filterParams.SetEditableParameter("TenantFilter", tenantFilterPtr, true);

	if (includeDeleted){
		imtcol::CDocumentCollectionFilter* documentFilterPtr = new imtcol::CDocumentCollectionFilter;
		documentFilterPtr->AddDocumentState(imtcol::IDocumentCollectionFilter::DS_ACTIVE);
		documentFilterPtr->AddDocumentState(imtcol::IDocumentCollectionFilter::DS_DISABLED);
		filterParams.SetEditableParameter("DocumentFilter", documentFilterPtr, true);
	}

	return m_objectCollectionCompPtr->GetElementIds(0, -1, &filterParams).contains(tagId);
}


void CTagCollectionControllerComp::InitOperationContextForTag(
			const imttag::ITag& tag,
			const QByteArray& tagId,
			const QString& operation,
			const imtgql::CGqlRequest& gqlRequest,
			istd::TDelPtr<imtbase::IOperationContext>& operationContextPtr) const
{
	if (!tag.IsSystem() && m_operationContextControllerCompPtr.IsValid()){
		operationContextPtr.SetPtr(m_operationContextControllerCompPtr->CreateOperationContext(operation.toUtf8(), tagId, &tag));

		return;
	}

	// Inserts and updates bind the document to the tenant of the context, so a product without
	// the context controller needs one too: a tag without a tenant is seen by nobody.
	imtbase::COperationContext* contextPtr = new imtbase::COperationContext;
	operationContextPtr.SetPtr(contextPtr);
	InitOperationContext(gqlRequest, operation, *contextPtr);

	// A system tag belongs to no tenant
	if (tag.IsSystem()){
		contextPtr->SetTenantId(QByteArray());
	}
}


bool CTagCollectionControllerComp::IsNameAvailable(
			const QString& name,
			bool isSystem,
			const QByteArray& excludedTagId,
			const imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	// A system name must be free in every tenant, a tenant name among the system tags and its own.
	const QByteArray tenantId = GetRequestTenantId(gqlRequest);
	const QByteArrayList foundTagIds = imttag::CTagNameLookup::FindTagIds(
				*m_objectCollectionCompPtr,
				name,
				isSystem ? nullptr : &tenantId,
				excludedTagId);
	if (!foundTagIds.isEmpty()){
		errorMessage = QStringLiteral("A tag named '%1' already exists").arg(name);

		return false;
	}

	return true;
}


bool CTagCollectionControllerComp::CheckWriteAccess(const imttag::ITag& tag, const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const
{
	if (tag.IsSystem() && !IsSuperuserRequest(gqlRequest)){
		errorMessage = QStringLiteral("Only the superuser can change system tags");

		return false;
	}

	return true;
}


imtbase::IObjectCollection::DataPtr CTagCollectionControllerComp::GetTagData(const QByteArray& tagId) const
{
	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!m_objectCollectionCompPtr->GetObjectData(tagId, dataPtr) || (dynamic_cast<const imttag::ITag*>(dataPtr.GetPtr()) == nullptr)){
		return imtbase::IObjectCollection::DataPtr();
	}

	return dataPtr;
}


// reimplemented (imtservergql::CObjectCollectionControllerCompBase)

QJsonObject CTagCollectionControllerComp::InsertObject(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const
{
	if (!m_objectCollectionCompPtr.IsValid()){
		errorMessage = QStringLiteral("Tag collection is not configured");

		return QJsonObject();
	}

	QByteArray tagId;
	istd::IChangeableUniquePtr objectPtr = CreateObjectFromRequest(gqlRequest, tagId, errorMessage);
	imttag::ITag* tagPtr = dynamic_cast<imttag::ITag*>(objectPtr.GetPtr());
	if (tagPtr == nullptr){
		if (errorMessage.isEmpty()){
			errorMessage = QStringLiteral("Tag could not be created from the request");
		}

		return QJsonObject();
	}

	if (tagId.isEmpty()){
		tagId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	}

	tagPtr->SetId(tagId);

	// Without a tenant there is no organization to own the tag.
	if (GetRequestTenantId(gqlRequest).isEmpty()){
		tagPtr->SetSystem(true);
	}

	if (!CheckWriteAccess(*tagPtr, gqlRequest, errorMessage) || !IsNameAvailable(tagPtr->GetName(), tagPtr->IsSystem(), QByteArray(), gqlRequest, errorMessage)){
		return QJsonObject();
	}

	istd::TDelPtr<imtbase::IOperationContext> operationContextPtr;
	InitOperationContextForTag(*tagPtr, tagId, QStringLiteral("Create"), gqlRequest, operationContextPtr);

	const QByteArray newTagId = m_objectCollectionCompPtr->InsertNewObject(
				"Tag",
				tagPtr->GetName(),
				tagPtr->GetDescription(),
				tagPtr,
				tagId,
				nullptr,
				nullptr,
				operationContextPtr.GetPtr());
	if (newTagId.isEmpty()){
		errorMessage = QStringLiteral("Tag '%1' could not be created").arg(tagPtr->GetName());

		return QJsonObject();
	}

	return CreateNotificationResponse(newTagId, true);
}


QJsonObject CTagCollectionControllerComp::UpdateObject(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const
{
	if (!m_objectCollectionCompPtr.IsValid()){
		errorMessage = QStringLiteral("Tag collection is not configured");

		return QJsonObject();
	}

	const imtgql::CGqlParamObject* inputParamPtr = gqlRequest.GetParamObject("input");
	const QByteArray tagId = (inputParamPtr != nullptr) ? inputParamPtr->GetParamArgumentValue("id").toByteArray() : QByteArray();

	imtbase::IObjectCollection::DataPtr dataPtr = GetTagData(tagId);
	imttag::ITag* tagPtr = dynamic_cast<imttag::ITag*>(dataPtr.GetPtr());
	if ((tagPtr == nullptr) || !IsTagVisible(tagId, gqlRequest)){
		errorMessage = QStringLiteral("The tag was deleted, or it belongs to another organization. Reload the page.");

		return QJsonObject();
	}

	if (!CheckWriteAccess(*tagPtr, gqlRequest, errorMessage)){
		return QJsonObject();
	}

	const bool wasSystem = tagPtr->IsSystem();
	const QString previousName = tagPtr->GetName();
	const QString previousColor = tagPtr->GetColor();

	if (!UpdateObjectFromRequest(gqlRequest, *tagPtr, errorMessage)){
		return QJsonObject();
	}

	tagPtr->SetId(tagId);

	if (tagPtr->IsSystem() != wasSystem){
		errorMessage = QStringLiteral("The system flag of a tag cannot be changed");

		return QJsonObject();
	}

	if ((tagPtr->GetName() != previousName) && !IsNameAvailable(tagPtr->GetName(), wasSystem, tagId, gqlRequest, errorMessage)){
		return QJsonObject();
	}

	istd::TDelPtr<imtbase::IOperationContext> operationContextPtr;
	InitOperationContextForTag(*tagPtr, tagId, QStringLiteral("Update"), gqlRequest, operationContextPtr);

	if (!m_objectCollectionCompPtr->SetObjectData(tagId, *tagPtr, istd::IChangeable::CM_WITHOUT_REFS, operationContextPtr.GetPtr())){
		errorMessage = QStringLiteral("The tag '%1' could not be saved. Try again.").arg(tagPtr->GetName());

		return QJsonObject();
	}

	m_objectCollectionCompPtr->SetElementName(tagId, tagPtr->GetName());
	m_objectCollectionCompPtr->SetElementDescription(tagId, tagPtr->GetDescription());

	// The lists of the tagged entities show the name and the color
	const bool isLookChanged = (tagPtr->GetName() != previousName) || (tagPtr->GetColor() != previousColor);
	if (isLookChanged && m_assignmentManagerCompPtr.IsValid()){
		m_assignmentManagerCompPtr->NotifyEntityTagsChanged(m_assignmentManagerCompPtr->GetTaggedEntityTypes(QByteArrayList() << tagId));
	}

	return CreateNotificationResponse(tagId, false);
}


sdl::V1_0::imtbase::CRemoveElementsPayload CTagCollectionControllerComp::OnRemoveElements(
			const sdl::V1_0::imtbase::CRemoveElementsGqlRequest& removeElementsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	const sdl::V1_0::imtbase::RemoveElementsRequestArguments arguments = removeElementsRequest.GetRequestedArguments();
	const QByteArrayList tagIds = (arguments.input && arguments.input->elementIds) ? arguments.input->elementIds->ToList() : QByteArrayList();

	// The assignments are removed together with the tags, so the tagged types are read before
	const QByteArrayList entityTypes = m_assignmentManagerCompPtr.IsValid() ? m_assignmentManagerCompPtr->GetTaggedEntityTypes(tagIds) : QByteArrayList();

	sdl::V1_0::imtbase::CRemoveElementsPayload response = BaseClass::OnRemoveElements(removeElementsRequest, gqlRequest, errorMessage);
	if (response.success && *response.success && m_assignmentManagerCompPtr.IsValid()){
		m_assignmentManagerCompPtr->NotifyEntityTagsChanged(entityTypes);
	}

	return response;
}


bool CTagCollectionControllerComp::OnBeforeRemoveElements(const QByteArrayList& elementIds, const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const
{
	for (const QByteArray& tagId : elementIds){
		imtbase::IObjectCollection::DataPtr dataPtr = GetTagData(tagId);
		const imttag::ITag* tagPtr = dynamic_cast<const imttag::ITag*>(dataPtr.GetPtr());
		if ((tagPtr == nullptr) || !IsTagVisible(tagId, gqlRequest)){
			errorMessage = QStringLiteral("The tag was deleted, or it belongs to another organization. Reload the page.");

			return false;
		}

		if (!CheckWriteAccess(*tagPtr, gqlRequest, errorMessage)){
			return false;
		}
	}

	return BaseClass::OnBeforeRemoveElements(elementIds, gqlRequest, errorMessage);
}


bool CTagCollectionControllerComp::OnBeforeSetObjectName(
			const QByteArray& /*objectId*/,
			QString& /*newName*/,
			const imtgql::CGqlRequest& /*gqlRequest*/,
			QString& errorMessage) const
{
	errorMessage = QStringLiteral("Tags are renamed with TagUpdate");

	return false;
}


sdl::V1_0::imtbase::CRestoreObjectsPayload CTagCollectionControllerComp::OnRestoreObjects(
			const sdl::V1_0::imtbase::CRestoreObjectsGqlRequest& restoreObjectsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	const sdl::V1_0::imtbase::RestoreObjectsRequestArguments arguments = restoreObjectsRequest.GetRequestedArguments();
	const QByteArrayList tagIds = (arguments.input && arguments.input->objectIds) ? arguments.input->objectIds->ToList() : QByteArrayList();

	// Deleted tags keep their tenant binding, so ownership is checked before anything changes.
	for (const QByteArray& tagId : tagIds){
		if (!IsTagVisible(tagId, gqlRequest, true)){
			errorMessage = QStringLiteral("The tag was deleted, or it belongs to another organization. Reload the page.");

			return sdl::V1_0::imtbase::CRestoreObjectsPayload();
		}
	}

	sdl::V1_0::imtbase::CRestoreObjectsPayload response = BaseClass::OnRestoreObjects(restoreObjectsRequest, gqlRequest, errorMessage);
	if (!response.success || !*response.success){
		return response;
	}

	// The tag data is readable only after the restore, so these checks run afterwards and revert on failure.
	for (const QByteArray& tagId : tagIds){
		imtbase::IObjectCollection::DataPtr dataPtr = GetTagData(tagId);
		const imttag::ITag* tagPtr = dynamic_cast<const imttag::ITag*>(dataPtr.GetPtr());

		QString checkError;
		bool isAllowed = (tagPtr != nullptr) && IsTagVisible(tagId, gqlRequest);
		isAllowed = isAllowed && CheckWriteAccess(*tagPtr, gqlRequest, checkError);
		isAllowed = isAllowed && IsNameAvailable(tagPtr->GetName(), tagPtr->IsSystem(), tagId, gqlRequest, checkError);
		if (!isAllowed){
			m_objectCollectionCompPtr->RemoveElements(imtbase::ICollectionInfo::Ids() << tagId);

			errorMessage = checkError.isEmpty() ? QStringLiteral("The tag cannot be restored") : checkError;
			response.success = false;

			return response;
		}
	}

	return response;
}


sdl::V1_0::imtbase::CRemoveElementSetPayload CTagCollectionControllerComp::OnRemoveElementSet(
			const sdl::V1_0::imtbase::CRemoveElementSetGqlRequest& /*removeElementSetRequest*/,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& errorMessage) const
{
	errorMessage = QStringLiteral("Tags are removed by ID");

	return sdl::V1_0::imtbase::CRemoveElementSetPayload();
}


sdl::V1_0::imtbase::CRestoreObjectSetPayload CTagCollectionControllerComp::OnRestoreObjectSet(
			const sdl::V1_0::imtbase::CRestoreObjectSetGqlRequest& /*restoreObjectSetRequest*/,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& errorMessage) const
{
	errorMessage = QStringLiteral("Tags are restored by ID");

	return sdl::V1_0::imtbase::CRestoreObjectSetPayload();
}


// reimplemented (sdl::V1_0::imttag::CTagCollectionControllerCompBase)

istd::IChangeableUniquePtr CTagCollectionControllerComp::CreateObjectFromRepresentation(
			const sdl::V1_0::imttag::CTagData& tagDataRepresentation,
			QByteArray& newObjectId,
			QString& errorMessage) const
{
	if (!m_tagFactCompPtr.IsValid()){
		errorMessage = QStringLiteral("Tag factory is not configured");

		return nullptr;
	}

	imttag::ITagUniquePtr tagPtr = m_tagFactCompPtr.CreateInstance();
	if (!tagPtr.IsValid()){
		errorMessage = QStringLiteral("Tag instance could not be created");

		return nullptr;
	}

	if (!FillTagFromRepresentation(tagDataRepresentation, *tagPtr, errorMessage)){
		return nullptr;
	}

	if (tagDataRepresentation.id){
		newObjectId = *tagDataRepresentation.id;
	}

	return tagPtr;
}


bool CTagCollectionControllerComp::UpdateObjectFromRepresentationRequest(
			const ::imtgql::CGqlRequest& /*rawGqlRequest*/,
			const sdl::V1_0::imttag::CTagUpdateGqlRequest& tagUpdateRequest,
			istd::IChangeable& object,
			QString& errorMessage) const
{
	const sdl::V1_0::imttag::TagUpdateRequestArguments arguments = tagUpdateRequest.GetRequestedArguments();
	if (!arguments.input || !arguments.input->item){
		errorMessage = QStringLiteral("Tag data is missing");

		return false;
	}

	imttag::ITag* tagPtr = dynamic_cast<imttag::ITag*>(&object);
	if (tagPtr == nullptr){
		errorMessage = QStringLiteral("Unable to update tag. Error: Object is invalid");

		return false;
	}

	return FillTagFromRepresentation(*arguments.input->item, *tagPtr, errorMessage);
}


} // namespace imttaggql


