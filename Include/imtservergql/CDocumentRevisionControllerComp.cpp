// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtservergql/CDocumentRevisionControllerComp.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/DocumentRevision.h>
#include <imtservergql/imtservergql.h>


// ImtCore includes
#include <imtauth/CTenantFilterParam.h>
#include <imtauthgql/imtauthgql.h>
#include <imtbase/COperationChanges.h>
#include <imtbase/IRevisionController.h>
#include <imtbase/CObjectCollection.h>
#include <imtcol/imtcol.h>
#include <imtservergql/DocumentSharing.h>


namespace
{


/**
 * Case-insensitive "contains" over the fields a revision row actually shows,
 * so what the user types matches what the user sees. An empty filter matches
 * everything.
 */
bool MatchesRevisionFilter(const sdl::V1_0::imtbase::CRevisionItem& revisionItem, const QString& filterText)
{
	if (filterText.isEmpty()){
		return true;
	}

	if (revisionItem.user && revisionItem.user->contains(filterText, Qt::CaseInsensitive)){
		return true;
	}
	if (revisionItem.description && revisionItem.description->contains(filterText, Qt::CaseInsensitive)){
		return true;
	}
	if (revisionItem.timestamp && revisionItem.timestamp->contains(filterText, Qt::CaseInsensitive)){
		return true;
	}
	if (revisionItem.revision && QString::number(*revisionItem.revision).contains(filterText)){
		return true;
	}

	return false;
}


} // namespace


namespace imtservergql
{


// protected methods

bool CDocumentRevisionControllerComp::IsCollectionSupported(const QByteArray& typeId) const
{
	return m_collectionIdsAttrPtr.FindValue(typeId) >= 0;
}


imtbase::IObjectCollection* CDocumentRevisionControllerComp::FindObjectCollection(const QByteArray& typeId) const
{
	if (!m_collectionIdsAttrPtr.IsValid()){
		return nullptr;
	}

	const int indexOfCollection = m_collectionIdsAttrPtr.FindValue(typeId);
	if (indexOfCollection < 0){
		return nullptr;
	}

	const int collectionsCount = m_objectCollectionsCompPtr.GetCount();
	if (indexOfCollection >= collectionsCount){
		SendCriticalMessage(0, QStringLiteral("Collection with id '%1' doesn't have a collection controller").arg(m_collectionIdsAttrPtr[indexOfCollection]));

		return nullptr;
	}
	
	return m_objectCollectionsCompPtr[indexOfCollection];
}


imtbase::IDocumentChangeGenerator* CDocumentRevisionControllerComp::FindDocumentChangeGenerator(const QByteArray& typeId) const
{
	int index = m_collectionIdsAttrPtr.FindValue(typeId);
	if (index < 0 || index >= m_documentChangeGeneratorsCompPtr.GetCount() ){
		return nullptr;
	}

	return m_documentChangeGeneratorsCompPtr[index];
}


const IObjectChangeChecker* CDocumentRevisionControllerComp::FindObjectChangeChecker(const QByteArray& collectionId) const
{
	const int index = m_collectionIdsAttrPtr.FindValue(collectionId);
	if (index < 0 || index >= m_objectChangeCheckersCompPtr.GetCount()){
		return nullptr;
	}

	return m_objectChangeCheckersCompPtr[index];
}


bool CDocumentRevisionControllerComp::CheckRevisionChange(
			const ::imtgql::CGqlRequest& gqlRequest,
			const QByteArray& collectionId,
			const imtbase::IObjectCollection& collection,
			const QByteArray& objectId,
			int revision,
			QString& errorMessage) const
{
	const IObjectChangeChecker* checkerPtr = FindObjectChangeChecker(collectionId);
	if (checkerPtr == nullptr){
		return true;
	}

	const imtbase::IRevisionController* revisionControllerPtr = collection.GetRevisionController();

	istd::IChangeableSharedPtr dataPtr;
	idoc::MetaInfoPtr dataMetaInfoPtr;
	if (revisionControllerPtr == nullptr || !revisionControllerPtr->GetRevisionData(collection, objectId, revision, dataPtr, dataMetaInfoPtr) || !dataPtr.IsValid()){
		errorMessage = QStringLiteral("Unable to read revision '%1' of '%2'").arg(QString::number(revision), QString::fromUtf8(objectId));

		return false;
	}

	return checkerPtr->CheckObjectChange(gqlRequest, objectId, dataPtr.GetPtr(), errorMessage);
}


bool CDocumentRevisionControllerComp::CheckDocumentAccess(
			const ::imtgql::CGqlRequest& gqlRequest,
			const QByteArray& collectionId,
			const imtbase::IObjectCollection& collection,
			const QByteArray& objectId,
			imtauth::IDocumentShareInfo::AccessLevel accessLevel,
			QString& errorMessage) const
{
	if (IsAccessCheckBypassed(gqlRequest)){
		return true;
	}

	const bool filterEnabled = m_tenantFilterEnabledAttrPtr.IsValid() ? *m_tenantFilterEnabledAttrPtr : false;
	if (!filterEnabled){
		QByteArrayList systemObjectIds;
		if (!SelectSystemDocuments(collection, {objectId}, systemObjectIds)){
			errorMessage = QStringLiteral("The space of the document '%1' could not be read").arg(QString::fromUtf8(objectId));

			return false;
		}

		if (systemObjectIds.isEmpty()){
			return true;
		}
	}

	istd::TDelPtr<imtauth::CTenantFilterParam> tenantFilterPtr(imtauthgql::CreateTenantFilterParam(gqlRequest));
	if (!tenantFilterPtr.IsValid()){
		return true;
	}

	SetEffectiveShares(*tenantFilterPtr, FindDocumentShareManager(collectionId));

	if (AreObjectsInSharingScope(collection, *tenantFilterPtr, {objectId}, imtauth::SS_ACCESSIBLE, accessLevel)){
		return true;
	}

	// Whether the document exists is no business of a request that may not read it
	const bool isReadable = accessLevel != imtauth::IDocumentShareInfo::DAL_VIEW
				&& AreObjectsInSharingScope(collection, *tenantFilterPtr, {objectId}, imtauth::SS_ACCESSIBLE, imtauth::IDocumentShareInfo::DAL_VIEW);

	errorMessage = isReadable
				? QStringLiteral("The revisions of the document '%1' cannot be changed by the user").arg(QString::fromUtf8(objectId))
				: QStringLiteral("The document '%1' does not exist").arg(QString::fromUtf8(objectId));

	return false;
}


const imtauth::IDocumentShareManager* CDocumentRevisionControllerComp::FindDocumentShareManager(const QByteArray& collectionId) const
{
	const int index = m_collectionIdsAttrPtr.FindValue(collectionId);
	if (index < 0 || index >= m_documentShareManagersCompPtr.GetCount()){
		return nullptr;
	}

	return m_documentShareManagersCompPtr[index];
}


// reimplemented (sdl::V1_0::imtbase::CDocumentRevisionGqlHandlerCompBase)

sdl::V1_0::imtbase::CRevisionInfoList CDocumentRevisionControllerComp::OnGetRevisionInfoList(
	const sdl::V1_0::imtbase::CGetRevisionInfoListGqlRequest& getRevisionInfoListRequest,
	const ::imtgql::CGqlRequest& gqlRequest,
	QString& errorMessage) const
{
	sdl::V1_0::imtbase::CRevisionInfoList response;
	
	sdl::V1_0::imtbase::GetRevisionInfoListRequestArguments arguments = getRevisionInfoListRequest.GetRequestedArguments();
	if (!arguments.input.has_value()){
		errorMessage = QStringLiteral("Unable to get revision list. Error: Request invalid");
		return  sdl::V1_0::imtbase::CRevisionInfoList();
	}
	QByteArray documentId;
	if (arguments.input->documentId){
		documentId = *arguments.input->documentId;
	}

	QByteArray collectionId;
	if (arguments.input->collectionId){
		collectionId = *arguments.input->collectionId;
	}

	if (!IsCollectionSupported(collectionId)){
		return sdl::V1_0::imtbase::CRevisionInfoList();
	}

	const imtbase::IObjectCollection* objectCollectionPtr = FindObjectCollection(collectionId);
	if (objectCollectionPtr == nullptr){
		errorMessage = QStringLiteral("Unable to get revision list. Error: No collection configured for '%1'").arg(collectionId);
		return sdl::V1_0::imtbase::CRevisionInfoList();
	}

	if (!CheckDocumentAccess(gqlRequest, collectionId, *objectCollectionPtr, documentId, imtauth::IDocumentShareInfo::DAL_VIEW, errorMessage)){
		return sdl::V1_0::imtbase::CRevisionInfoList();
	}

	const IObjectChangeChecker* checkerPtr = FindObjectChangeChecker(collectionId);
	if (checkerPtr != nullptr && !checkerPtr->CheckObjectRead(gqlRequest, documentId, errorMessage)){
		return sdl::V1_0::imtbase::CRevisionInfoList();
	}

	response.documentId = (documentId);

	const imtbase::IRevisionController* revisionControllerPtr = objectCollectionPtr->GetRevisionController();
	if (revisionControllerPtr == nullptr){
		errorMessage = QStringLiteral("Unable to get revision list for document '%1'. Error: revision controller is invalid").arg(documentId);
		return sdl::V1_0::imtbase::CRevisionInfoList();
	}

	imtbase::IDocumentChangeGenerator* documentChangeGeneratorPtr = FindDocumentChangeGenerator(collectionId);

	QByteArray languageId;
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr != nullptr){
		languageId = gqlContextPtr->GetLanguageId();
	}

	// Optional paging and text filtering. Without viewParams the whole list is
	// returned, which is what callers predating those fields expect.
	int offset = 0;
	int count = -1;
	QString filterText;
	if (arguments.input->viewParams){
		const auto& viewParams = *arguments.input->viewParams;
		if (viewParams.offset){
			offset = qMax(0, *viewParams.offset);
		}
		if (viewParams.count){
			count = qMax(0, *viewParams.count);
		}
		if (viewParams.filterModel){
			const auto& filterModel = *viewParams.filterModel;
			if (filterModel.textFilter && filterModel.textFilter->text){
				filterText = *filterModel.textFilter->text;
			}
		}
	}

	imtbase::IRevisionController::RevisionInfoList revisionInfoList = revisionControllerPtr->GetRevisionInfoList(*objectCollectionPtr, documentId);
	imtsdl::TElementList<sdl::V1_0::imtbase::CRevisionItem> revisionItemList;

	// The active revision and the total are properties of the whole list, not of
	// the requested page, so both are determined before paging is applied.
	int matchedCount = 0;
	for (const imtbase::IRevisionController::RevisionInfo& revisionInfo : revisionInfoList){
		sdl::V1_0::imtbase::CRevisionItem revisionItem;

		if (revisionInfo.isRevisionAvailable){
			response.activeRevision = revisionInfo.revision;
		}

		revisionItem.revision = revisionInfo.revision;
		revisionItem.user = revisionInfo.user;
		revisionItem.isActive = (revisionInfo.isRevisionAvailable);
		revisionItem.timestamp = imtcol::CCollectionRepresentationConverter::ToIsoUtcText(imtcol::CCollectionRepresentationConverter::FromStoredTime(revisionInfo.timestamp));

		if (documentChangeGeneratorPtr != nullptr){
			imtbase::CObjectCollection changeCollection;

			// Delegates that store the changelog separately return it in 'changes', older ones in 'comment'.
			const QByteArray changes = revisionInfo.changes.isEmpty() ? revisionInfo.comment.toUtf8() : revisionInfo.changes;
			if (imtbase::COperationChanges::FromJson(changes, changeCollection)){
				QString operationDescription = documentChangeGeneratorPtr->GetOperationDescription(changeCollection, languageId);
				revisionItem.description = operationDescription;
			}
		}

		if (!MatchesRevisionFilter(revisionItem, filterText)){
			continue;
		}

		const int matchIndex = matchedCount;
		++matchedCount;

		if (matchIndex < offset){
			continue;
		}
		if (count >= 0 && revisionItemList.size() >= count){
			continue;
		}

		revisionItemList << revisionItem;
	}

	response.totalCount = matchedCount;
	response.revisions = std::move(revisionItemList);

	return response;
}


sdl::V1_0::imtbase::CBackupRevisionResponse CDocumentRevisionControllerComp::OnBackupRevision(
	const sdl::V1_0::imtbase::CBackupRevisionGqlRequest& /*backupRevisionRequest*/,
	const ::imtgql::CGqlRequest& /*gqlRequest*/,
	QString& /*errorMessage*/) const
{
	return sdl::V1_0::imtbase::CBackupRevisionResponse();
}


sdl::V1_0::imtbase::CRestoreRevisionResponse CDocumentRevisionControllerComp::OnRestoreRevision(
	const sdl::V1_0::imtbase::CRestoreRevisionGqlRequest& restoreRevisionRequest,
	const ::imtgql::CGqlRequest& gqlRequest,
	QString& errorMessage) const
{
	sdl::V1_0::imtbase::CRestoreRevisionResponse response;
	
	sdl::V1_0::imtbase::RestoreRevisionRequestArguments arguments = restoreRevisionRequest.GetRequestedArguments();
	if (!arguments.input.has_value()){
		errorMessage = QStringLiteral("Unable to restore revision. Error: Request invalid");
		return {};
	}

	QByteArray documentId;
	if (arguments.input->objectId){
		documentId = *arguments.input->objectId;
	}
	
	int revisionNumber = -1;
	if (arguments.input->revision){
		revisionNumber = *arguments.input->revision;
	}
	
	QByteArray collectionId;
	if (arguments.input->collectionId){
		collectionId = *arguments.input->collectionId;
	}
	
	if (!IsCollectionSupported(collectionId)){
		return {};
	}

	imtbase::IObjectCollection* objectCollectionPtr = FindObjectCollection(collectionId);
	if (objectCollectionPtr == nullptr){
		errorMessage = QStringLiteral("Unable to set revision '%1' for document '%2'. Error: No collection configured for '%3'")
					.arg(QString::number(revisionNumber), documentId, collectionId);
		return {};
	}

	const imtbase::IRevisionController* revisionControllerPtr = objectCollectionPtr->GetRevisionController();
	if (revisionControllerPtr == nullptr){
		errorMessage = QStringLiteral("Unable to set revision '%1' for document '%2'. Error: revision controller is invalid").arg(QString::number(revisionNumber), documentId);
		return {};
	}

	if (!CheckDocumentAccess(gqlRequest, collectionId, *objectCollectionPtr, documentId, imtauth::IDocumentShareInfo::DAL_EDIT, errorMessage)){
		return {};
	}

	if (!CheckRevisionChange(gqlRequest, collectionId, *objectCollectionPtr, documentId, revisionNumber, errorMessage)){
		return {};
	}

	bool ok = revisionControllerPtr->RestoreRevision(*objectCollectionPtr, documentId, revisionNumber);
	if (!ok){
		errorMessage = QStringLiteral("Unable to set revision '%1' for document '%2'. Error: Restoring object failed").arg(QString::number(revisionNumber), documentId);
		return {};
	}

	response.result = (ok);

	return response;
}


sdl::V1_0::imtbase::CExportRevisionResponse CDocumentRevisionControllerComp::OnExportRevision(
	const sdl::V1_0::imtbase::CExportRevisionGqlRequest& /*exportRevisionRequest*/,
	const ::imtgql::CGqlRequest& /*gqlRequest*/,
	QString& /*errorMessage*/) const
{
	return sdl::V1_0::imtbase::CExportRevisionResponse();
}


sdl::V1_0::imtbase::CDeleteRevisionResponse CDocumentRevisionControllerComp::OnDeleteRevision(
	const sdl::V1_0::imtbase::CDeleteRevisionGqlRequest& deleteRevisionRequest,
	const ::imtgql::CGqlRequest& gqlRequest,
	QString& errorMessage) const
{
	sdl::V1_0::imtbase::CDeleteRevisionResponse response;

	sdl::V1_0::imtbase::DeleteRevisionRequestArguments arguments = deleteRevisionRequest.GetRequestedArguments();
	if (!arguments.input.has_value()){
		errorMessage = QStringLiteral("Unable to delete revision. Error: Request invalid");
		return {};
	}

	QByteArray documentId;
	if (arguments.input->objectId){
		documentId = *arguments.input->objectId;
	}
	
	int revisionNumber = -1;
	if (arguments.input->revision){
		revisionNumber = *arguments.input->revision;
	}
	

	QByteArray collectionId;
	if (arguments.input->collectionId){
		collectionId = *arguments.input->collectionId;
	}

	if (!IsCollectionSupported(collectionId)){
		return {};
	}

	imtbase::IObjectCollection* objectCollectionPtr = FindObjectCollection(collectionId);
	if (objectCollectionPtr == nullptr){
		errorMessage = QStringLiteral("Unable to delete revision '%1' for document '%2'. Error: No collection configured for '%3'")
					.arg(QString::number(revisionNumber), documentId, collectionId);
		return {};
	}

	if (!CheckDocumentAccess(gqlRequest, collectionId, *objectCollectionPtr, documentId, imtauth::IDocumentShareInfo::DAL_OWNER, errorMessage)){
		return {};
	}

	const IObjectChangeChecker* checkerPtr = FindObjectChangeChecker(collectionId);
	if (checkerPtr != nullptr && !checkerPtr->CheckObjectChange(gqlRequest, documentId, nullptr, errorMessage)){
		return {};
	}

	const imtbase::IRevisionController* revisionControllerPtr = objectCollectionPtr->GetRevisionController();
	if (revisionControllerPtr == nullptr){
		errorMessage = QStringLiteral("Unable to delete revision '%1' for document '%2'. Error: revision controller is invalid").arg(QString::number(revisionNumber), documentId);
		return {};
	}

	bool ok = revisionControllerPtr->DeleteRevision(*objectCollectionPtr, documentId, revisionNumber);

	response.result = (ok);

	return response;
}


// reimplemented (imtgql::IGqlRequestHandler)

bool CDocumentRevisionControllerComp::IsRequestSupported(const imtgql::CGqlRequest& gqlRequest) const
{
	bool isSupported = BaseClass::IsRequestSupported(gqlRequest);
	if (!isSupported){
		return false;
	}

	const imtgql::CGqlParamObject* inputObjectPtr = gqlRequest.GetParamObject("input");
	if (inputObjectPtr == nullptr){
		return false;
	}
	
	QByteArray collectionId = inputObjectPtr->GetParamArgumentValue(
												sdl::V1_0::imtbase::CGetRevisionInfoListInput::GetRevisionInfoListInputFields::CollectionId.toUtf8()).toByteArray();
	if (collectionId.isEmpty()){
		return false;
	}

	return IsCollectionSupported(collectionId);
}


// reimplemented (imtservergql::CPermissibleGqlRequestHandlerComp)

bool CDocumentRevisionControllerComp::CheckPermissions(const imtgql::CGqlRequest& gqlRequest, QString& /*errorMessage*/) const
{
	QByteArrayList collectionIds;
	for (int i = 0; i < m_collectionIdsAttrPtr.GetCount(); ++i){
		collectionIds.append(m_collectionIdsAttrPtr[i]);
	}

	QByteArrayList revisionPermissionPaths;
	for (int i = 0; i < m_revisionPermissionPathsAttrPtr.GetCount(); ++i){
		revisionPermissionPaths.append(m_revisionPermissionPathsAttrPtr[i]);
	}

	QString refusalReason;
	if (imtservergql::CheckRevisionPermissions(gqlRequest, collectionIds, revisionPermissionPaths, refusalReason)){
		return true;
	}

	SendWarningMessage(0, QStringLiteral("Command '%1' refused: %2").arg(QString::fromUtf8(gqlRequest.GetCommandId()), refusalReason));

	return false;
}

} // namespace imtservergql


