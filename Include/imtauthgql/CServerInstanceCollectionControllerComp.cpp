// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CServerInstanceCollectionControllerComp.h>


// ImtCore includes
#include <imtauthgql/imtauthgql.h>
#include <imtauthgql/ServerInstanceRepresentation.h>
#include <imtbase/IObjectCollectionIterator.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/ServerTokens.h>


namespace imtauthgql
{


// protected methods

// reimplemented (sdl::V1_0::imtauth::CServerInstanceEntryCollectionControllerCompBase)

bool CServerInstanceCollectionControllerComp::CreateRepresentationFromObject(
			const imtbase::IObjectCollectionIterator& objectCollectionIterator,
			const sdl::V1_0::imtauth::CServerInstancesListGqlRequest& /*listRequest*/,
			sdl::V1_0::imtauth::CServerInstance& representationObject,
			QString& errorMessage) const
{
	imtbase::IObjectCollection::DataPtr dataPtr;
	const imtauth::IServerInstance* instancePtr = objectCollectionIterator.GetObjectData(dataPtr) ? dynamic_cast<const imtauth::IServerInstance*>(dataPtr.GetPtr()) : nullptr;
	if (instancePtr == nullptr){
		errorMessage = QStringLiteral("Unable to read the registered server '%1'").arg(QString::fromUtf8(objectCollectionIterator.GetObjectId()));

		return false;
	}

	CreateServerInstanceRepresentation(objectCollectionIterator.GetObjectId(), *instancePtr, *m_tokenManagerCompPtr, representationObject);
	// The table keeps no type: every row is of the one type of the collection
	representationObject.typeId = m_objectTypeIdAttrPtr.GetCount() > 0 ? m_objectTypeIdAttrPtr[0] : objectCollectionIterator.GetObjectTypeId();

	return true;
}


// reimplemented (imtservergql::CPermissibleGqlRequestHandlerComp)

bool CServerInstanceCollectionControllerComp::CheckPermissions(const imtgql::CGqlRequest& gqlRequest, QString& /*errorMessage*/) const
{
	return IsSuperuserSessionRequest(gqlRequest);
}


} // namespace imtauthgql


