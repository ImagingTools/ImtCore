// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtservergql/CCollectionDocumentServiceControllerComp.h>
#include <imtbasesdl/SDL/1.0/CPP/CollectionDocumentService.h>
#include <imtbasesdl/SDL/1.0/CPP/UndoManager.h>


// ACF includes
#include <istd/TDelPtr.h>

// ImtCore includes
#include <imtbase/COperationContext.h>
#include <imtbase/UpdateRevisionBase.h>
#include <imtauth/CUserInfo.h>
#include <imtauthgql/imtauthgql.h>
#include <imtdoc/imtdoc.h>
#include <imtservergql/DocumentSharing.h>
#include <imtservergql/imtservergql.h>


namespace imtservergql
{


// protected methods

// reimplemented (CCollectionDocumentServiceGqlHandlerCompBase)

CDM::CDocumentList CCollectionDocumentServiceControllerComp::OnGetOpenedDocumentList(
			const CDM::CGetOpenedDocumentListGqlRequest& /*getOpenedDocumentListRequest*/,
			const::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	CDM::CDocumentList retVal;
	retVal.documentList.emplace();

	if (m_documentManagerCompPtr.IsValid()){
		QByteArray workspaceId = GetWorkspaceId(gqlRequest);

		imtdoc::IDocumentService::DocumentList list = m_documentManagerCompPtr->GetOpenedDocumentList(workspaceId);
		for (const imtdoc::IDocumentService::DocumentListItem& info : list){
			CDM::CDocumentInfo sdlInfo;

			sdlInfo.documentId = info.documentId;
			sdlInfo.documentName = info.name;
			sdlInfo.objectId = imtdoc::SourceRefToObjectId(info.documentSourceRef);
			sdlInfo.objectTypeId = info.typeId;
			sdlInfo.isDirty = info.isDirty;
			sdlInfo.hasNameProvider = info.hasNameProvider;
			sdlInfo.isLoading = info.isLoading;
			sdlInfo.isReadOnly = info.isReadOnly;

			retVal.documentList->append(sdlInfo);
		}
	}

	return retVal;
}


CDM::CDocumentInfo CCollectionDocumentServiceControllerComp::OnCreateNewDocument(
			const CDM::CCreateNewDocumentGqlRequest& createNewDocumentRequest,
			const::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	CDM::CDocumentInfo retVal;

	const auto& arguments = createNewDocumentRequest.GetRequestedArguments();

	auto documentTypeId = arguments.input;
	if (!documentTypeId->typeId){
		errorMessage = "Invalid GraphQL request params";

		return retVal;
	}

	QByteArray workspaceId = GetWorkspaceId(gqlRequest);
	if (workspaceId.isEmpty()){
		SendWarningMessage(0, "Unable to get user-ID from context");
	}

	if (m_documentManagerCompPtr.IsValid()) {
		const QByteArray proposedSourceDocumentId = documentTypeId->proposedSourceDocumentId
					? *documentTypeId->proposedSourceDocumentId
					: QByteArray();
		imtdoc::IDocumentService::TaskParams taskParams;
		taskParams.workspaceId = workspaceId;
		taskParams.documentTypeId = *documentTypeId->typeId;
		taskParams.proposedSourceDocumentId = proposedSourceDocumentId;
		taskParams.singleDocumentInstance = documentTypeId->singleDocumentInstance.value_or(false);
		QByteArray taskId = m_documentManagerCompPtr->BeginDocumentTask(imtdoc::IDocumentService::TT_NEW, taskParams);
		imtdoc::IDocumentService::TaskResult taskResult = m_documentManagerCompPtr->WaitForTaskFinished(taskId);
		QByteArray documentId = taskResult.documentId;
		if (documentId.isEmpty()){
			errorMessage = "Unable to create document or undo manager";

			return retVal;
		}

		QString documentName;
		m_documentManagerCompPtr->GetDocumentName(workspaceId, documentId, documentName);

		retVal.documentId = documentId;
		retVal.documentName = documentName;
		retVal.objectTypeId = *documentTypeId->typeId;
		retVal.objectId = QByteArray();
		retVal.isDirty = true;
		retVal.hasNameProvider = false;
		retVal.isLoading = false;
		retVal.isReadOnly = false;

		imtdoc::IDocumentService::DocumentList list = m_documentManagerCompPtr->GetOpenedDocumentList(workspaceId);
		for (const imtdoc::IDocumentService::DocumentListItem& info : list){
			if (info.documentId == documentId){
				retVal.hasNameProvider = info.hasNameProvider;
				break;
			}
		}
	}

	return retVal;
}


CDM::CDocumentInfo CCollectionDocumentServiceControllerComp::OnOpenDocument(
			const CDM::COpenDocumentGqlRequest& openDocumentRequest,
			const::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	CDM::CDocumentInfo retVal;

	const auto& arguments = openDocumentRequest.GetRequestedArguments();
	if (!arguments.input.has_value()){
		errorMessage = QStringLiteral("The input is required");
		return retVal;
	}

	auto objectId = arguments.input;
	if (!objectId->id){
		errorMessage = "Invalid GraphQL request params";

		return retVal;
	}

	QByteArray workspaceId = GetWorkspaceId(gqlRequest);
	if (workspaceId.isEmpty()){
		SendWarningMessage(0, "Unable to get user-ID from context");
	}

	if (!CheckObjectAccess(gqlRequest, *objectId->id, imtauth::IDocumentShareInfo::DAL_VIEW, errorMessage)){
		return retVal;
	}

	if (m_documentManagerCompPtr.IsValid()) {
		imtdoc::IDocumentService::TaskParams taskParams;
		taskParams.workspaceId = workspaceId;
		taskParams.documentSourceRef = imtdoc::ObjectIdToSourceRef(*objectId->id);
		taskParams.singleDocumentInstance = objectId->singleInstanceMode.value_or(false);
		QByteArray taskId = m_documentManagerCompPtr->BeginDocumentTask(imtdoc::IDocumentService::TT_OPEN, taskParams);
		imtdoc::IDocumentService::TaskResult taskResult = m_documentManagerCompPtr->WaitForTaskFinished(taskId);
		QByteArray documentId = taskResult.documentId;
		if (documentId.isEmpty()){
			errorMessage = taskResult.errorMessage.isEmpty()
						? QStringLiteral("Unable to open document or create undo manager")
						: taskResult.errorMessage;

			return retVal;
		}

		retVal.documentId = documentId;
		retVal.objectId = *objectId->id;
		retVal.isDirty = false;
		retVal.hasNameProvider = false;
		retVal.isLoading = true;
		retVal.isReadOnly = false;

		imtdoc::IDocumentService::DocumentList list = m_documentManagerCompPtr->GetOpenedDocumentList(workspaceId);
		for (const imtdoc::IDocumentService::DocumentListItem& info : list){
			if (info.documentId == documentId){
				retVal.documentName = info.name;
				retVal.objectTypeId = info.typeId;
				retVal.hasNameProvider = info.hasNameProvider;
				retVal.isLoading = info.isLoading;
				retVal.isReadOnly = info.isReadOnly;
				break;
			}
		}
	}

	return retVal;
}


CDM::CDocumentInfo CCollectionDocumentServiceControllerComp::OnGetDocumentName(
			const CDM::CGetDocumentNameGqlRequest& getDocumentNameRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	CDM::CDocumentInfo retVal;

	const auto& arguments = getDocumentNameRequest.GetRequestedArguments();
	if (!arguments.input.has_value()){
		errorMessage = QStringLiteral("The input is required");
		return retVal;
	}

	auto documentId = arguments.input;
	if (!documentId->id){
		errorMessage = "Invalid GraphQL request params";

		return retVal;
	}

	QByteArray workspaceId = GetWorkspaceId(gqlRequest);
	if (workspaceId.isEmpty()){
		SendWarningMessage(0, "Unable to get user-ID from context");
	}

	if (m_documentManagerCompPtr.IsValid()) {
		QString name;
		imtdoc::IDocumentService::OperationStatus status = m_documentManagerCompPtr->GetDocumentName(workspaceId, *documentId->id, name);

		switch (status){
		case imtdoc::IDocumentService::OS_OK:{
			retVal.documentId = *documentId->id;
			retVal.documentName = name;
			break;
		}

		case imtdoc::IDocumentService::OS_INVALID_WORKSPACE_ID:
			errorMessage = "Invalid user-ID";
			break;

		case imtdoc::IDocumentService::OS_INVALID_DOCUMENT_ID:
			errorMessage = "Invalid document ID";
			break;
		default:
			Q_ASSERT(false);
			break;
		}
	}

	return retVal;
}


CDM::CDocumentOperationStatus CCollectionDocumentServiceControllerComp::OnSetDocumentName(
			const CDM::CSetDocumentNameGqlRequest& setDocumentNameRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	CDM::CDocumentOperationStatus retVal;

	const auto& arguments = setDocumentNameRequest.GetRequestedArguments();
	if (!arguments.input.has_value()){
		errorMessage = QStringLiteral("The input is required");
		return retVal;
	}
	auto documentId = arguments.input;
	if (!documentId->documentId || !documentId->documentName){
		errorMessage = "Invalid GraphQL request params";

		return retVal;
	}

	QByteArray workspaceId = GetWorkspaceId(gqlRequest);
	if (workspaceId.isEmpty()){
		SendWarningMessage(0, "Unable to get user-ID from context");
	}

	if (m_documentManagerCompPtr.IsValid()) {
		if (IsDocumentReadOnly(workspaceId, *documentId->documentId)){
			errorMessage = QStringLiteral("Document is read-only");
			retVal.status = CDM::EDocumentOperationStatus::Failed;

			return retVal;
		}

		imtdoc::IDocumentService::OperationStatus status = m_documentManagerCompPtr->SetDocumentName(workspaceId, *documentId->documentId, *documentId->documentName);
		switch (status){
		case imtdoc::IDocumentService::OS_OK:
			retVal.status = CDM::EDocumentOperationStatus::Success;
			break;
		case imtdoc::IDocumentService::OS_INVALID_WORKSPACE_ID:
			errorMessage = "Invalid user-ID";
			retVal.status = CDM::EDocumentOperationStatus::InvalidUserId;
			break;
		case imtdoc::IDocumentService::OS_INVALID_DOCUMENT_ID:
			retVal.status = CDM::EDocumentOperationStatus::InvalidDocumentId;
			errorMessage = "Invalid document ID";
			break;
		case imtdoc::IDocumentService::OS_FAILED:
			retVal.status = CDM::EDocumentOperationStatus::Failed;
			errorMessage = "Failed to set document name";
			break;
		default:
			Q_ASSERT(false);
			break;
		}
	}

	return retVal;
}


CDM::CDocumentOperationStatus CCollectionDocumentServiceControllerComp::OnSaveDocument(
			const CDM::CSaveDocumentGqlRequest& saveDocumentRequest,
			const::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	CDM::CDocumentOperationStatus retVal;

	const auto& arguments = saveDocumentRequest.GetRequestedArguments();
	if (!arguments.input.has_value()){
		errorMessage = QStringLiteral("The input is required");
		return retVal;
	}
	auto saveDocumentInput = arguments.input;
	if (!saveDocumentInput->documentId || !saveDocumentInput->documentName){
		errorMessage = "Invalid GraphQL request params";

		return retVal;
	}

	QByteArray workspaceId = GetWorkspaceId(gqlRequest);
	if (workspaceId.isEmpty()){
		SendWarningMessage(0, "Unable to get user-ID from context");
	}

	if (m_documentManagerCompPtr.IsValid()) {
		if (IsDocumentReadOnly(workspaceId, *saveDocumentInput->documentId)){
			errorMessage = QStringLiteral("Document is read-only");
			retVal.status = CDM::EDocumentOperationStatus::Failed;
			retVal.message = errorMessage;

			return retVal;
		}

		const QByteArray collectionObjectId = GetCollectionObjectId(workspaceId, *saveDocumentInput->documentId);
		const bool isNewObject = collectionObjectId.isEmpty();

		if (!isNewObject && !CheckObjectAccess(gqlRequest, collectionObjectId, imtauth::IDocumentShareInfo::DAL_EDIT, errorMessage)){
			retVal.status = CDM::EDocumentOperationStatus::Failed;
			retVal.message = errorMessage;

			return retVal;
		}

		istd::TDelPtr<imtbase::IOperationContext> operationContextPtr;
		operationContextPtr.SetPtr(CreateRequestOperationContext(gqlRequest));

		if (operationContextPtr.IsValid()){
			GenerateDocumentChanges(workspaceId, *saveDocumentInput->documentId, *operationContextPtr);
		}

		imtdoc::IDocumentService::TaskParams taskParams;
		taskParams.workspaceId = workspaceId;
		taskParams.documentId = *saveDocumentInput->documentId;
		taskParams.documentName = *saveDocumentInput->documentName;
		taskParams.operationContextPtr = operationContextPtr.GetPtr();
		if (gqlRequest.GetRequestContext() != nullptr){
			taskParams.languageId = gqlRequest.GetRequestContext()->GetLanguageId();
		}
		QByteArray taskId = m_documentManagerCompPtr->BeginDocumentTask(imtdoc::IDocumentService::TT_SAVE, taskParams);
		imtdoc::IDocumentService::TaskResult taskResult = m_documentManagerCompPtr->WaitForTaskFinished(taskId);
		QString saveErrorMessage = taskResult.errorMessage;
		imtdoc::IDocumentService::OperationStatus status = taskResult.status;
		QString responseMessage;
		switch (status){
		case imtdoc::IDocumentService::OS_OK:
			retVal.status = CDM::EDocumentOperationStatus::Success;
			{
				QString resolvedName;
				if (m_documentManagerCompPtr->GetDocumentName(workspaceId, *saveDocumentInput->documentId, resolvedName) == imtdoc::IDocumentService::OS_OK){
					retVal.documentName = resolvedName;
				}

				CreateUserActionLog(workspaceId, *saveDocumentInput->documentId, isNewObject ? imtauth::IUserRecentAction::s_createActionTypeId : imtauth::IUserRecentAction::s_updateActionTypeId, resolvedName, gqlRequest);
			}
			break;
		case imtdoc::IDocumentService::OS_INVALID_WORKSPACE_ID:
			retVal.status = CDM::EDocumentOperationStatus::InvalidUserId;
			responseMessage = "Invalid user-ID";
			break;
		case imtdoc::IDocumentService::OS_INVALID_DOCUMENT_ID:
			retVal.status = CDM::EDocumentOperationStatus::InvalidDocumentId;
			responseMessage = "Invalid document ID";
			break;
		case imtdoc::IDocumentService::OS_INVALID_DOCUMENT_DATA:
			retVal.status = CDM::EDocumentOperationStatus::InvalidDocumentData;
			responseMessage = saveErrorMessage.isEmpty() ? "Document data is invalid" : saveErrorMessage;
			break;
		case imtdoc::IDocumentService::OS_FAILED:
			retVal.status = CDM::EDocumentOperationStatus::Failed;
			responseMessage = saveErrorMessage.isEmpty() ? "Failed to save document" : saveErrorMessage;
			break;
		default:
			break;
		}
		if (!responseMessage.isEmpty()) {
			retVal.message = responseMessage;
			errorMessage = responseMessage;
		}
	}

	return retVal;
}


CDM::CDocumentOperationStatus CCollectionDocumentServiceControllerComp::OnCloseDocument(
			const CDM::CCloseDocumentGqlRequest& closeDocumentRequest,
			const::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	CDM::CDocumentOperationStatus retVal;

	const auto& arguments = closeDocumentRequest.GetRequestedArguments();
	if (!arguments.input.has_value()){
		errorMessage = QStringLiteral("The input is required");
		return retVal;
	}
	auto documentId = arguments.input;
	if (!documentId->id){
		errorMessage = "Invalid GraphQL request params";

		return retVal;
	}

	QByteArray workspaceId = GetWorkspaceId(gqlRequest);
	if (workspaceId.isEmpty()){
		SendWarningMessage(0, "Unable to get user-ID from context");
	}

	if (m_documentManagerCompPtr.IsValid()) {
		imtdoc::IDocumentService::DocumentList openedList = m_documentManagerCompPtr->GetOpenedDocumentList(workspaceId);
		for (const imtdoc::IDocumentService::DocumentListItem& info : openedList){
			if (info.documentId == *documentId->id && info.singleDocumentInstance){
				const QString responseMessage = "Close document is forbidden for single-instance document";
				retVal.status = CDM::EDocumentOperationStatus::Failed;
				retVal.message = responseMessage;
				errorMessage = responseMessage;

				return retVal;
			}
		}

		imtdoc::IDocumentService::TaskParams taskParams;
		taskParams.workspaceId = workspaceId;
		taskParams.documentId = *documentId->id;
		QByteArray taskId = m_documentManagerCompPtr->BeginDocumentTask(imtdoc::IDocumentService::TT_CLOSE, taskParams);
		imtdoc::IDocumentService::TaskResult taskResult = m_documentManagerCompPtr->WaitForTaskFinished(taskId);
		imtdoc::IDocumentService::OperationStatus status = taskResult.status;
		switch (status){
		case imtdoc::IDocumentService::OS_OK:
			retVal.status = CDM::EDocumentOperationStatus::Success;
			break;
		case imtdoc::IDocumentService::OS_INVALID_WORKSPACE_ID:
			retVal.status = CDM::EDocumentOperationStatus::InvalidUserId;
			break;
		case imtdoc::IDocumentService::OS_INVALID_DOCUMENT_ID:
			retVal.status = CDM::EDocumentOperationStatus::InvalidDocumentId;
			break;
		case imtdoc::IDocumentService::OS_FAILED:
			retVal.status = CDM::EDocumentOperationStatus::Failed;
			break;
		default:
			break;
		}
	}

	return retVal;
}


sdl::V1_0::imtbase::CUndoInfo CCollectionDocumentServiceControllerComp::OnGetUndoInfo(
			const CDM::CGetUndoInfoGqlRequest& getUndoInfoRequest,
			const::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CUndoInfo retVal;
	retVal.status.emplace();

	const auto& arguments = getUndoInfoRequest.GetRequestedArguments();
	if (!arguments.input.has_value()){
		errorMessage = QStringLiteral("The input is required");
		return retVal;
	}
	auto documentId = arguments.input;
	if (!documentId->id){
		errorMessage = "Invalid GraphQL request params";

		retVal.status->status = sdl::V1_0::imtbase::EUndoStatus::Failed;

		return retVal;
	}

	retVal.documentId = documentId->id;

	QByteArray workspaceId = GetWorkspaceId(gqlRequest);
	if (workspaceId.isEmpty()){
		SendWarningMessage(0, "Unable to get user-ID from context");
	}

	if (m_documentManagerCompPtr.IsValid()) {
		idoc::IUndoManager* undoManagerPtr = nullptr;
		const imtdoc::IDocumentService::OperationStatus status = m_documentManagerCompPtr->GetDocumentUndoManager(workspaceId, *documentId->id, undoManagerPtr);

		// Data, not an error: a resyncing client closes the document. After a restart the user has no entry at all.
		const bool isDocumentUnknown = !workspaceId.isEmpty()
					&& (status == imtdoc::IDocumentService::OS_INVALID_DOCUMENT_ID || status == imtdoc::IDocumentService::OS_INVALID_WORKSPACE_ID);
		if (isDocumentUnknown){
			retVal.status->status = sdl::V1_0::imtbase::EUndoStatus::InvalidDocumentId;

			return retVal;
		}

		if (status != imtdoc::IDocumentService::OS_OK || undoManagerPtr == nullptr){
			errorMessage = "Undo manager not available";

			retVal.status->status = sdl::V1_0::imtbase::EUndoStatus::Failed;

			return retVal;
		}

		retVal.isDirty = undoManagerPtr->GetDocumentChangeFlag() != idoc::IDocumentStateComparator::DCF_EQUAL;

		// The undo state alone says nothing about a document that was never saved; the service's own
		// flag covers that case too.
		const imtdoc::IDocumentService::DocumentList documentList = m_documentManagerCompPtr->GetOpenedDocumentList(workspaceId);
		for (const imtdoc::IDocumentService::DocumentListItem& info : documentList){
			if (info.documentId == *documentId->id){
				retVal.isDirty = info.isDirty;
				break;
			}
		}

		retVal.status.emplace().status = sdl::V1_0::imtbase::EUndoStatus::Success;

		int count = undoManagerPtr->GetAvailableUndoSteps();
		retVal.availableUndoSteps = count;
		retVal.undoLevelDescriptions.emplace();
		for (int i = 0; i < count; i++){
			QString description = undoManagerPtr->GetUndoLevelDescription(i);
			retVal.undoLevelDescriptions->append(description);
		}

		count = undoManagerPtr->GetAvailableRedoSteps();
		retVal.availableRedoSteps = count;
		retVal.redoLevelDescriptions.emplace();
		for (int i = 0; i < count; i++){
			QString description = undoManagerPtr->GetRedoLevelDescription(i);
			retVal.redoLevelDescriptions->append(description);
		}

		retVal.status->status = sdl::V1_0::imtbase::EUndoStatus::Success;
	}

	return retVal;
}


sdl::V1_0::imtbase::CUndoStatus CCollectionDocumentServiceControllerComp::OnDoUndo(
			const CDM::CDoUndoGqlRequest& doUndoRequest,
			const::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CUndoStatus retVal;
	retVal.status.emplace();

	const auto& arguments = doUndoRequest.GetRequestedArguments();

	istd::TNullableValue<CDM::CCollectionUndoRedoInput> collectionUndoRedoInput = arguments.input;

	if (!collectionUndoRedoInput || !collectionUndoRedoInput->undoRedoInput){
		errorMessage = "Invalid GraphQL request params";
		
		return retVal;
	}

	istd::TNullableValue<sdl::V1_0::imtbase::CUndoRedoInput> undoRedoInput = collectionUndoRedoInput->undoRedoInput;

	if (!undoRedoInput || !undoRedoInput->documentId || !undoRedoInput->steps){
		errorMessage = "Invalid GraphQL request params";

		retVal.status = sdl::V1_0::imtbase::EUndoStatus::InvalidDocumentId;

		return retVal;
	}

	QByteArray documentId = *undoRedoInput->documentId;
	QByteArray workspaceId = GetWorkspaceId(gqlRequest);

	if (workspaceId.isEmpty()){
		SendWarningMessage(0, "Unable to get user-ID from context");
	}

	if (m_documentManagerCompPtr.IsValid()) {
		if (IsDocumentReadOnly(workspaceId, documentId)){
			errorMessage = QStringLiteral("Document is read-only");

			retVal.status = sdl::V1_0::imtbase::EUndoStatus::Failed;

			return retVal;
		}

		idoc::IUndoManager* undoManagerPtr = nullptr;
		if (m_documentManagerCompPtr->GetDocumentUndoManager(workspaceId, documentId, undoManagerPtr) != imtdoc::IDocumentService::OS_OK || undoManagerPtr == nullptr) {
			errorMessage = "Undo manager not available";

			retVal.status = sdl::V1_0::imtbase::EUndoStatus::Failed;

			return retVal;
		}

		if (undoManagerPtr->GetAvailableUndoSteps() < *undoRedoInput->steps){
			errorMessage = "The number of available undo steps is less than requested";

			retVal.status = sdl::V1_0::imtbase::EUndoStatus::InvalidStepCount;

			return retVal;
		}

		if (!undoManagerPtr->DoUndo(*undoRedoInput->steps)){
			errorMessage = "Undo operation failed";

			retVal.status = sdl::V1_0::imtbase::EUndoStatus::Failed;

			return retVal;
		}

		retVal.status = sdl::V1_0::imtbase::EUndoStatus::Success;
	}

	return retVal;
}


sdl::V1_0::imtbase::CUndoStatus CCollectionDocumentServiceControllerComp::OnDoRedo(
			const CDM::CDoRedoGqlRequest& doRedoRequest,
			const::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CUndoStatus retVal;
	retVal.status.emplace();

	const auto& arguments = doRedoRequest.GetRequestedArguments();

	istd::TNullableValue<CDM::CCollectionUndoRedoInput> collectionUndoRedoInput = arguments.input;

	if (!collectionUndoRedoInput || !collectionUndoRedoInput->undoRedoInput){
		errorMessage = "Invalid GraphQL request params";

		return retVal;
	}

	istd::TNullableValue<sdl::V1_0::imtbase::CUndoRedoInput> undoRedoInput = collectionUndoRedoInput->undoRedoInput;

	if (!undoRedoInput || !undoRedoInput->documentId || !undoRedoInput->steps){
		errorMessage = "Invalid GraphQL request params";

		retVal.status = sdl::V1_0::imtbase::EUndoStatus::InvalidDocumentId;

		return retVal;
	}

	QByteArray documentId = *undoRedoInput->documentId;
	QByteArray workspaceId = GetWorkspaceId(gqlRequest);

	if (workspaceId.isEmpty()){
		SendWarningMessage(0, "Unable to get user-ID from context");
	}

	if (m_documentManagerCompPtr.IsValid()) {
		if (IsDocumentReadOnly(workspaceId, documentId)){
			errorMessage = QStringLiteral("Document is read-only");

			retVal.status = sdl::V1_0::imtbase::EUndoStatus::Failed;

			return retVal;
		}

		idoc::IUndoManager* undoManagerPtr = nullptr;
		if (m_documentManagerCompPtr->GetDocumentUndoManager(workspaceId, documentId, undoManagerPtr) != imtdoc::IDocumentService::OS_OK || undoManagerPtr == nullptr) {
			errorMessage = "Undo manager not available";

			retVal.status = sdl::V1_0::imtbase::EUndoStatus::Failed;

			return retVal;
		}

		if (undoManagerPtr->GetAvailableRedoSteps() < *undoRedoInput->steps){
			errorMessage = "The number of available redo steps is less than requested";

			retVal.status = sdl::V1_0::imtbase::EUndoStatus::InvalidStepCount;

			return retVal;
		}

		if (!undoManagerPtr->DoRedo(*undoRedoInput->steps)){
			errorMessage = "Redo operation failed";

			retVal.status = sdl::V1_0::imtbase::EUndoStatus::Failed;

			return retVal;
		}

		retVal.status = sdl::V1_0::imtbase::EUndoStatus::Success;
	}

	return retVal;
}


sdl::V1_0::imtbase::CUndoStatus CCollectionDocumentServiceControllerComp::OnResetUndo(
			const CDM::CResetUndoGqlRequest& resetUndoRequest,
			const::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CUndoStatus retVal;
	retVal.status.emplace();

	const auto& arguments = resetUndoRequest.GetRequestedArguments();
	if (!arguments.input.has_value()){
		errorMessage = QStringLiteral("The input is required");
		return retVal;
	}
	auto documentId = arguments.input;
	if (!documentId->id){
		errorMessage = "Invalid GraphQL request params";

		retVal.status = sdl::V1_0::imtbase::EUndoStatus::InvalidDocumentId;

		return retVal;
	}

	QByteArray workspaceId = GetWorkspaceId(gqlRequest);

	if (workspaceId.isEmpty()){
		SendWarningMessage(0, "Unable to get user-ID from context");
	}

	if (m_documentManagerCompPtr.IsValid()) {
		if (IsDocumentReadOnly(workspaceId, *documentId->id)){
			errorMessage = QStringLiteral("Document is read-only");

			retVal.status = sdl::V1_0::imtbase::EUndoStatus::Failed;

			return retVal;
		}

		idoc::IUndoManager* undoManagerPtr = nullptr;
		if (m_documentManagerCompPtr->GetDocumentUndoManager(workspaceId, *documentId->id, undoManagerPtr) != imtdoc::IDocumentService::OS_OK || undoManagerPtr == nullptr) {
			errorMessage = "Undo manager not available";

			retVal.status = sdl::V1_0::imtbase::EUndoStatus::Failed;

			return retVal;
		}

		undoManagerPtr->ResetUndo();

		retVal.status = sdl::V1_0::imtbase::EUndoStatus::Success;
	}

	return retVal;
}


// reimplemented (::imtservergql::CPermissibleGqlRequestHandlerComp)

bool CCollectionDocumentServiceControllerComp::IsRequestSupported(const imtgql::CGqlRequest& gqlRequest) const
{
	bool isSupported = BaseClass::IsRequestSupported(gqlRequest);
	if (isSupported){
		const imtgql::CGqlParamObject* inputParamPtr = gqlRequest.GetParamObject("input");
		if (inputParamPtr == nullptr){
			return false;
		}

		QByteArray collectionId = inputParamPtr->GetParamArgumentValue("collectionId").toByteArray();
		if (!m_documentManagerCompPtr.IsValid() || (collectionId != *m_collectionIdAttrPtr)){
			return false;
		}

		return true;
	}

	return false;
}


// private methods

bool CCollectionDocumentServiceControllerComp::CheckObjectAccess(
			const ::imtgql::CGqlRequest& gqlRequest,
			const QByteArray& objectId,
			imtauth::IDocumentShareInfo::AccessLevel accessLevel,
			QString& errorMessage) const
{
	if (gqlRequest.GetRequestContext() == nullptr){
		return true;
	}

	const QString lostMessage = QStringLiteral("The document was removed or is no longer available to you. Copy the changes you need and close it.");
	if (m_objectChangeCheckerCompPtr.IsValid()){
		if (!m_objectChangeCheckerCompPtr->CheckObjectRead(gqlRequest, objectId, errorMessage)){
			if (accessLevel != imtauth::IDocumentShareInfo::DAL_VIEW){
				errorMessage = lostMessage;
			}

			return false;
		}

		return accessLevel == imtauth::IDocumentShareInfo::DAL_VIEW || m_objectChangeCheckerCompPtr->CheckObjectChange(gqlRequest, objectId, nullptr, errorMessage);
	}

	if (m_isOrganizationCheckedAttrPtr.IsValid() && !*m_isOrganizationCheckedAttrPtr){
		return true;
	}

	// Without the collection nobody could tell whose document it is
	if (!m_objectCollectionCompPtr.IsValid()){
		SendErrorMessage(0, QStringLiteral("The documents of the collection '%1' are neither opened nor saved: 'ObjectCollection' was not set").arg(QString::fromUtf8(*m_collectionIdAttrPtr)));
		errorMessage = QStringLiteral("The access to the documents cannot be checked");

		return false;
	}

	if (HasObjectAccess(*m_objectCollectionCompPtr, m_documentShareManagerCompPtr.GetPtr(), gqlRequest, {objectId}, accessLevel)){
		return true;
	}

	if (accessLevel == imtauth::IDocumentShareInfo::DAL_VIEW){
		errorMessage = QStringLiteral("Document does not exist");
	}
	else if (HasObjectAccess(*m_objectCollectionCompPtr, m_documentShareManagerCompPtr.GetPtr(), gqlRequest, {objectId}, imtauth::IDocumentShareInfo::DAL_VIEW)){
		errorMessage = QStringLiteral("The organization may not change the document");
	}
	else{
		errorMessage = lostMessage;
	}

	return false;
}


bool CCollectionDocumentServiceControllerComp::IsDocumentReadOnly(const QByteArray& workspaceId, const QByteArray& documentId) const
{
	if (!m_documentManagerCompPtr.IsValid()){
		return false;
	}

	const imtdoc::IDocumentService::DocumentList documentList = m_documentManagerCompPtr->GetOpenedDocumentList(workspaceId);
	for (const imtdoc::IDocumentService::DocumentListItem& documentItem : documentList){
		if (documentItem.documentId == documentId){
			return documentItem.isReadOnly;
		}
	}

	return false;
}


bool CCollectionDocumentServiceControllerComp::IsDocumentOpened(const QByteArray& workspaceId, const QByteArray& documentId) const
{
	if (!m_documentManagerCompPtr.IsValid()){
		return false;
	}

	const imtdoc::IDocumentService::DocumentList documentList = m_documentManagerCompPtr->GetOpenedDocumentList(workspaceId);
	for (const imtdoc::IDocumentService::DocumentListItem& documentItem : documentList){
		if (documentItem.documentId == documentId){
			return true;
		}
	}

	return false;
}


QByteArray CCollectionDocumentServiceControllerComp::GetCollectionObjectId(const QByteArray& workspaceId, const QByteArray& documentId) const
{
	if (!m_documentManagerCompPtr.IsValid()){
		return QByteArray();
	}

	return imtdoc::GetDocumentObjectId(*m_documentManagerCompPtr, workspaceId, documentId);
}


void CCollectionDocumentServiceControllerComp::GenerateDocumentChanges(
			const QByteArray& workspaceId,
			const QByteArray& documentId,
			imtbase::IOperationContext& operationContext) const
{
	if (!m_documentChangeGeneratorCompPtr.IsValid() || !m_documentManagerCompPtr.IsValid()){
		return;
	}

	imtbase::CObjectCollection* changesCollectionPtr = dynamic_cast<imtbase::CObjectCollection*>(operationContext.GetChangesCollection());
	if (changesCollectionPtr == nullptr){
		return;
	}

	const istd::IChangeable* documentDataPtr = m_documentManagerCompPtr->GetDocumentPtr(workspaceId, documentId);
	if (documentDataPtr == nullptr){
		return;
	}

	// An empty object-ID means the document was never stored, so saving it creates a new element.
	const QByteArray objectId = GetCollectionObjectId(workspaceId, documentId);
	const QByteArray operationTypeId = objectId.isEmpty() ? QByteArrayLiteral("Create") : QByteArrayLiteral("Update");

	// Read before the changes are generated: the collection refuses the update as a conflict if the object is changed
	// before it is stored, so the changes always describe the revision that the update replaces.
	if (!objectId.isEmpty()){
		imtbase::SetUpdateRevisionBase(m_documentChangeGeneratorCompPtr.GetPtr(), objectId, operationContext);
	}

	QString errorMessage;
	if (!m_documentChangeGeneratorCompPtr->GenerateDocumentChanges(
				operationTypeId, objectId, documentDataPtr, *changesCollectionPtr, errorMessage, nullptr)){
		SendWarningMessage(0, QStringLiteral("Unable to generate document changes for '%1'. Error: %2")
					.arg(QString::fromUtf8(objectId), errorMessage));
	}
}


QString CCollectionDocumentServiceControllerComp::GetObjectTypeName(const QByteArray& typeId) const
{
	const iprm::IOptionsList* typesPtr = m_objectCollectionCompPtr.IsValid() ? m_objectCollectionCompPtr->GetObjectTypesInfo() : nullptr;
	if (typesPtr != nullptr){
		for (int i = 0; i < typesPtr->GetOptionsCount(); ++i){
			if (typesPtr->GetOptionId(i) == typeId){
				return typesPtr->GetOptionName(i);
			}
		}
	}

	return QString::fromUtf8(typeId);
}


void CCollectionDocumentServiceControllerComp::CreateUserActionLog(
			const QByteArray& workspaceId,
			const QByteArray& documentId,
			const QByteArray& actionTypeId,
			const QString& documentName,
			const ::imtgql::CGqlRequest& gqlRequest) const
{
	if (!m_userActionManagerCompPtr.IsValid()){
		return;
	}

	imtauth::IUserRecentAction::TargetInfo targetInfo;
	targetInfo.id = GetCollectionObjectId(workspaceId, documentId);
	targetInfo.name = documentName.isEmpty() ? QString::fromUtf8(targetInfo.id) : documentName;
	targetInfo.source = *m_collectionIdAttrPtr;

	const imtdoc::IDocumentService::DocumentList documentList = m_documentManagerCompPtr->GetOpenedDocumentList(workspaceId);
	for (const imtdoc::IDocumentService::DocumentListItem& documentItem : documentList){
		if (documentItem.documentId == documentId){
			targetInfo.typeId = documentItem.typeId;
			targetInfo.typeName = GetObjectTypeName(documentItem.typeId);
			break;
		}
	}

	imtauth::IUserRecentAction::ActionTypeInfo actionTypeInfo;
	actionTypeInfo.id = actionTypeId;
	if (actionTypeId == imtauth::IUserRecentAction::s_createActionTypeId){
		actionTypeInfo.name = QStringLiteral("Create");
		actionTypeInfo.description = QStringLiteral("Object created");
	}
	else{
		actionTypeInfo.name = QStringLiteral("Update");
		actionTypeInfo.description = QStringLiteral("Object changed");
	}

	imtauth::IUserRecentAction::UserInfo userInfo;
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr != nullptr){
		const imtauth::CIdentifiableUserInfo* userInfoPtr = dynamic_cast<const imtauth::CIdentifiableUserInfo*>(gqlContextPtr->GetUserInfo());
		if (userInfoPtr != nullptr){
			userInfo.id = userInfoPtr->GetObjectUuid();
			userInfo.name = userInfoPtr->GetName();
			if (gqlContextPtr->GetPrincipalKind() == imtgql::IGqlContext::PK_USER){
				imtbase::TenantType tenantType = imtbase::TT_ORGANIZATION;
				const QByteArray tenantId = imtgql::GetDataTenantId(*gqlContextPtr, tenantType);
				userInfo.scope = imtauth::IUserRecentAction::MakeScope(gqlContextPtr->GetProductId(), tenantType, tenantId);
			}
		}
	}

	if (!m_userActionManagerCompPtr->CreateUserAction(userInfo, actionTypeInfo, targetInfo)){
		SendWarningMessage(0, QStringLiteral("Unable to record user action '%1' for document '%2'").arg(QString::fromUtf8(actionTypeId), QString::fromUtf8(targetInfo.id)));
	}
}


QByteArray CCollectionDocumentServiceControllerComp::GetWorkspaceId(const ::imtgql::CGqlRequest& gqlRequest) const
{
	return GetDocumentWorkspaceId(gqlRequest);
}


} // namespace imtservergql

