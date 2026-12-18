// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtservergql/CGqlCollectionImportControllerComp.h>


// ImtCore includes
#include <imtgql/IGqlContext.h>
#include <imtgql/imtgql.h>

#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/CollectionImport.h>


namespace imtservergql
{


// protected methods

// reimplemented (sdl::V1_0::imtbase::CCollectionImportGqlHandlerCompBase)

collectionImport::CSessionStatus CGqlCollectionImportControllerComp::OnBeginCollectionImportSession(
	const collectionImport::CBeginCollectionImportSessionGqlRequest& request,
	const ::imtgql::CGqlRequest& gqlRequest,
	QString& errorMessage) const
{
	collectionImport::CSessionStatus retVal;

	Q_ASSERT(m_collectionImportControllerCompPtr.IsValid());
	if (!m_collectionImportControllerCompPtr.IsValid()){
		errorMessage = tr("Collection import controller unavailable");

		return retVal;
	}

	retVal.status = collectionImport::Status::Failed;

	imtservergql::ICollectionImportController::SessionInfo sessionInfo;
	FillRequestSpace(gqlRequest, sessionInfo);
	if (FillSessionInfo(request, sessionInfo, errorMessage)){
		if (m_collectionImportControllerCompPtr->BeginCollectionImportSession(sessionInfo, errorMessage)){
			retVal.status = collectionImport::Status::Success;
		}
	}

	return retVal;
}


void CGqlCollectionImportControllerComp::FillRequestSpace(
	const ::imtgql::CGqlRequest& gqlRequest,
	imtservergql::ICollectionImportController::SessionInfo& sessionInfo)
{
	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	if (contextPtr != nullptr){
		sessionInfo.tenantId = imtgql::GetDataTenantId(*contextPtr, sessionInfo.tenantType);
	}
}


collectionImport::CSessionStatus CGqlCollectionImportControllerComp::OnCancelCollectionImportSession(
	const collectionImport::CCancelCollectionImportSessionGqlRequest& request,
	const::imtgql::CGqlRequest& /*gqlRequest*/,
	QString& errorMessage) const
{
	collectionImport::CSessionStatus retVal;

	Q_ASSERT(m_collectionImportControllerCompPtr.IsValid());
	if (!m_collectionImportControllerCompPtr.IsValid()){
		errorMessage = tr("Collection import controller unavailable");

		return retVal;
	}

	retVal.status = collectionImport::Status::Failed;

	QByteArray sessionId = GetCancelSessionId(request);
	if (!sessionId.isEmpty()){
		if (m_collectionImportControllerCompPtr->CancelCollectionImportSession(sessionId, errorMessage)){
			retVal.status = collectionImport::Status::Success;
		}
	}
	else{
		errorMessage = tr("Invalid import request");
	}

	return retVal;
}


} // namespace imtservergql


