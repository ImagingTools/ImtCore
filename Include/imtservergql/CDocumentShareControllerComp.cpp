// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtservergql/CDocumentShareControllerComp.h>


// ImtCore includes
#include <imtservergql/DocumentSharing.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/DocumentShares.h>


namespace imtservergql
{


// protected methods

// reimplemented (sdl::V1_0::imtbase::CDocumentSharesGqlHandlerCompBase)

sdl::V1_0::imtbase::CGetOrganizationDocumentSharesPayload CDocumentShareControllerComp::OnGetOrganizationDocumentShares(
			const sdl::V1_0::imtbase::CGetOrganizationDocumentSharesGqlRequest& getOrganizationDocumentSharesRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CGetOrganizationDocumentSharesPayload response;

	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	const QByteArray tenantId = gqlContextPtr != nullptr ? gqlContextPtr->GetTenantId() : QByteArray();
	if (tenantId.isEmpty()){
		errorMessage = QStringLiteral("Document shares exist only within an organization");
		return response;
	}

	sdl::V1_0::imtbase::GetOrganizationDocumentSharesRequestArguments arguments = getOrganizationDocumentSharesRequest.GetRequestedArguments();
	const QString direction = arguments.input->direction.value_or(QString());
	const QByteArray contractId = arguments.input->contractId.value_or(QByteArray());

	// The shares with the organizations the relationship ended with are revoked before they are shown
	m_documentShareManagerCompPtr->RemoveUnrelatedShares(tenantId);

	imtauth::DocumentShares shares;
	if (direction == QStringLiteral("Incoming")){
		shares = m_documentShareManagerCompPtr->GetIncomingShares(tenantId);
	}
	else if (direction == QStringLiteral("Outgoing")){
		shares = m_documentShareManagerCompPtr->GetOutgoingShares(tenantId);
	}
	else{
		errorMessage = QStringLiteral("Invalid direction '%1'").arg(direction);
		return response;
	}

	response.shares.Emplace();
	for (const imtauth::IDocumentShareInfoSharedPtr& sharePtr : shares){
		if (contractId.isEmpty() || sharePtr->GetContractId() == contractId){
			response.shares->push_back(CreateDocumentShareRepresentation(*sharePtr, m_documentShareManagerCompPtr.GetPtr(), tenantId));
		}
	}

	return response;
}


sdl::V1_0::imtbase::CSetDocumentSharesStatusPayload CDocumentShareControllerComp::OnSetDocumentSharesStatus(
			const sdl::V1_0::imtbase::CSetDocumentSharesStatusGqlRequest& setDocumentSharesStatusRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CSetDocumentSharesStatusPayload response;
	response.success = false;

	sdl::V1_0::imtbase::SetDocumentSharesStatusRequestArguments arguments = setDocumentSharesStatusRequest.GetRequestedArguments();
	QByteArrayList shareIds;
	if (arguments.input->shareIds){
		shareIds = arguments.input->shareIds->ToList();
	}

	const QString status = arguments.input->status.value_or(QString());

	imtauth::IDocumentShareInfo::ShareStatus shareStatus = imtauth::IDocumentShareInfo::DSS_PENDING;
	if (status == QStringLiteral("Active")){
		shareStatus = imtauth::IDocumentShareInfo::DSS_ACTIVE;
	}
	else if (status == QStringLiteral("Declined")){
		shareStatus = imtauth::IDocumentShareInfo::DSS_DECLINED;
	}
	else{
		errorMessage = QStringLiteral("Invalid status '%1'").arg(status);
		return response;
	}

	if (!CheckShareSide(gqlRequest, shareIds, SSI_TARGET, errorMessage)){
		return response;
	}

	// The owner is told of the shares whose status this changes only
	QByteArrayList changedShareIds;
	for (const imtauth::IDocumentShareInfoSharedPtr& sharePtr : GetShares(shareIds)){
		if (sharePtr->GetStatus() != shareStatus){
			changedShareIds.append(sharePtr->GetShareId());
		}
	}

	// A nullable payload field tells whether it is set, not its value: the result is kept apart
	const bool isDone = m_documentShareManagerCompPtr->SetShareStatus(shareIds, shareStatus);
	response.success = isDone;
	if (isDone && shareStatus != imtauth::IDocumentShareInfo::DSS_PENDING){
		const imtauth::IContractEventInfo::EventType eventType = shareStatus == imtauth::IDocumentShareInfo::DSS_DECLINED
					? imtauth::IContractEventInfo::ET_DOCUMENT_SHARES_DECLINED
					: imtauth::IContractEventInfo::ET_DOCUMENT_SHARES_ACCEPTED;
		RecordShareEvents(m_contractDocumentJournalCompPtr.GetPtr(), gqlRequest, eventType, GetShares(changedShareIds), true);
	}

	return response;
}


sdl::V1_0::imtbase::CSetDocumentShareGroupsPayload CDocumentShareControllerComp::OnSetDocumentShareGroups(
			const sdl::V1_0::imtbase::CSetDocumentShareGroupsGqlRequest& setDocumentShareGroupsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CSetDocumentShareGroupsPayload response;
	response.success = false;

	sdl::V1_0::imtbase::SetDocumentShareGroupsRequestArguments arguments = setDocumentShareGroupsRequest.GetRequestedArguments();
	const QByteArray shareId = arguments.input->shareId.value_or(QByteArray());

	QByteArrayList groupIds;
	if (arguments.input->groupIds){
		groupIds = arguments.input->groupIds->ToList();
	}

	if (!CheckShareSide(gqlRequest, {shareId}, SSI_TARGET, errorMessage)){
		return response;
	}

	response.success = m_documentShareManagerCompPtr->SetShareTargetGroups(shareId, groupIds);

	return response;
}


sdl::V1_0::imtbase::CSetDocumentShareDistributionPayload CDocumentShareControllerComp::OnSetDocumentShareDistribution(
			const sdl::V1_0::imtbase::CSetDocumentShareDistributionGqlRequest& setDocumentShareDistributionRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CSetDocumentShareDistributionPayload response;
	response.success = false;

	sdl::V1_0::imtbase::SetDocumentShareDistributionRequestArguments arguments = setDocumentShareDistributionRequest.GetRequestedArguments();
	QByteArrayList shareIds;
	if (arguments.input->shareIds){
		shareIds = arguments.input->shareIds->ToList();
	}

	QByteArrayList groupIds;
	if (arguments.input->groupIds){
		groupIds = arguments.input->groupIds->ToList();
	}

	imtauth::IDocumentShareInfo::DistributionMode mode = imtauth::IDocumentShareInfo::DDM_UNDISTRIBUTED;
	const QString modeName = arguments.input->distributionMode.value_or(QString());
	if (!DocumentDistributionModeFromString(modeName, mode)){
		errorMessage = QStringLiteral("Invalid distribution '%1'").arg(modeName);
		return response;
	}

	if (!CheckShareSide(gqlRequest, shareIds, SSI_TARGET, errorMessage)){
		return response;
	}

	response.success = m_documentShareManagerCompPtr->SetShareDistribution(shareIds, mode, groupIds);

	return response;
}


sdl::V1_0::imtbase::CUpdateDocumentSharesPayload CDocumentShareControllerComp::OnUpdateDocumentShares(
			const sdl::V1_0::imtbase::CUpdateDocumentSharesGqlRequest& updateDocumentSharesRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CUpdateDocumentSharesPayload response;
	response.success = false;

	sdl::V1_0::imtbase::UpdateDocumentSharesRequestArguments arguments = updateDocumentSharesRequest.GetRequestedArguments();
	QByteArrayList shareIds;
	if (arguments.input->shareIds){
		shareIds = arguments.input->shareIds->ToList();
	}

	const imtauth::IDocumentShareInfo::AccessLevel accessLevel = DocumentAccessLevelFromString(arguments.input->accessLevel.value_or(QString()));
	if (accessLevel == imtauth::IDocumentShareInfo::DAL_NONE){
		errorMessage = QStringLiteral("Invalid access level");
		return response;
	}

	const QString validUntilText = arguments.input->validUntil.value_or(QString());
	const QDateTime validUntil = QDateTime::fromString(validUntilText, Qt::ISODateWithMs);
	if (!validUntilText.isEmpty() && (!validUntil.isValid() || validUntil <= QDateTime::currentDateTimeUtc())){
		errorMessage = QStringLiteral("Invalid expiration time '%1'").arg(validUntilText);
		return response;
	}

	if (!CheckShareSide(gqlRequest, shareIds, SSI_OWNER, errorMessage)){
		return response;
	}

	const bool isDone = m_documentShareManagerCompPtr->UpdateShares(shareIds, accessLevel, validUntil, arguments.input->message.value_or(QString()));
	response.success = isDone;
	if (!isDone){
		response.errorMessage = QStringLiteral("The document shares could not be changed");
	}
	else{
		RecordShareEvents(m_contractDocumentJournalCompPtr.GetPtr(), gqlRequest, imtauth::IContractEventInfo::ET_DOCUMENT_SHARES_CHANGED, GetShares(shareIds), false);
	}

	return response;
}


sdl::V1_0::imtbase::CRemoveOrganizationDocumentSharesPayload CDocumentShareControllerComp::OnRemoveOrganizationDocumentShares(
			const sdl::V1_0::imtbase::CRemoveOrganizationDocumentSharesGqlRequest& removeOrganizationDocumentSharesRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CRemoveOrganizationDocumentSharesPayload response;
	response.success = false;

	sdl::V1_0::imtbase::RemoveOrganizationDocumentSharesRequestArguments arguments = removeOrganizationDocumentSharesRequest.GetRequestedArguments();
	QByteArrayList shareIds;
	if (arguments.input->shareIds){
		shareIds = arguments.input->shareIds->ToList();
	}

	if (!CheckShareSide(gqlRequest, shareIds, SSI_OWNER, errorMessage)){
		return response;
	}

	const imtauth::DocumentShares removedShares = GetShares(shareIds);
	const bool isDone = m_documentShareManagerCompPtr->RemoveShares(shareIds);
	response.success = isDone;
	if (isDone){
		RecordShareEvents(m_contractDocumentJournalCompPtr.GetPtr(), gqlRequest, imtauth::IContractEventInfo::ET_DOCUMENT_SHARES_REVOKED, removedShares, false);
	}

	return response;
}


// private methods

imtauth::DocumentShares CDocumentShareControllerComp::GetShares(const QByteArrayList& shareIds) const
{
	imtauth::DocumentShares retVal;
	for (const QByteArray& shareId : shareIds){
		imtauth::IDocumentShareInfoUniquePtr sharePtr = m_documentShareManagerCompPtr->GetShare(shareId);
		if (sharePtr.IsValid()){
			retVal.append(imtauth::IDocumentShareInfoSharedPtr::CreateFromUnique(std::move(sharePtr)));
		}
	}

	return retVal;
}


bool CDocumentShareControllerComp::CheckShareSide(const imtgql::CGqlRequest& gqlRequest, const QByteArrayList& shareIds, ShareSide side, QString& errorMessage) const
{
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	const QByteArray tenantId = gqlContextPtr != nullptr ? gqlContextPtr->GetTenantId() : QByteArray();

	if (tenantId.isEmpty() || shareIds.isEmpty()){
		errorMessage = QStringLiteral("No document shares of an organization selected");
		return false;
	}

	for (const QByteArray& shareId : shareIds){
		const imtauth::IDocumentShareInfoUniquePtr sharePtr = m_documentShareManagerCompPtr->GetShare(shareId);
		const QByteArray sideTenantId = !sharePtr.IsValid() ? QByteArray() : side == SSI_OWNER ? sharePtr->GetOwnerTenantId() : sharePtr->GetTargetTenantId();
		if (sideTenantId.isEmpty() || sideTenantId != tenantId){
			errorMessage = side == SSI_OWNER
						? QStringLiteral("Only the organization owning the document can change or remove its shares")
						: QStringLiteral("Only the organization receiving the document can change its share");
			return false;
		}
	}

	return true;
}


} // namespace imtservergql


