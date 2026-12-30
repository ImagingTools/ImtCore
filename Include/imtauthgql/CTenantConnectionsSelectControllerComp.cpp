// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CTenantConnectionsSelectControllerComp.h>


// Qt includes
#include <QSet>

// ImtCore includes
#include "imtbasesdl/SDL/1.0/CPP/FilterableSelect.h"


namespace imtauthgql
{


// reimplemented (imtgql::IGqlRequestHandler)


sdl::V1_0::imtbase::CGetSelectableItemsPayload CTenantConnectionsSelectControllerComp::OnGetSelectableItems(
			const sdl::V1_0::imtbase::CGetSelectableItemsGqlRequest& getSelectableItemsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	if (!m_connectionManagerCompPtr.IsValid()){
		return sdl::V1_0::imtbase::CGetSelectableItemsPayload();
	}

	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr == nullptr || gqlContextPtr->GetTenantId().isEmpty()){
		return sdl::V1_0::imtbase::CGetSelectableItemsPayload();
	}

	const QByteArray currentTenantId = gqlContextPtr->GetTenantId();

	sdl::V1_0::imtbase::CGetSelectableItemsPayload payload = BaseClass::OnGetSelectableItems(getSelectableItemsRequest, gqlRequest, errorMessage);
	if (!errorMessage.isEmpty()){
		return sdl::V1_0::imtbase::CGetSelectableItemsPayload();
	}

	if (!payload.items.HasValue()){
		return payload;
	}

	const QByteArrayList tenantIds = m_connectionManagerCompPtr->GetConnectedTenantIds(currentTenantId);
	const QSet<QByteArray> connectedTenantIds(tenantIds.cbegin(), tenantIds.cend());

	imtsdl::TElementList<sdl::V1_0::imtbase::CSelectableItemData> filteredItems;
	for (const auto& item : payload.items->ToList()){
		if (item.id && connectedTenantIds.contains(*item.id)){
			filteredItems << item;
		}
	}

	payload.items = filteredItems;
	if (payload.notification.HasValue()){
		payload.notification->totalCount = filteredItems.size();
		payload.notification->pagesCount = 1;
	}

	return payload;
}


} // imtauthgql

