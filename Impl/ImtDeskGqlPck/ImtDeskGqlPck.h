// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtdeskgql/CTicketCollectionControllerComp.h>
#include <imtdeskgql/CTicketCollectionDocumentServiceComp.h>
#include <imtdeskgql/CEntityContextTicketsControllerComp.h>
#include <imtdeskgql/CTicketNotificationProducerComp.h>
#include <imtdeskgql/CTaskCollectionControllerComp.h>
#include <imtdeskgql/CTaskControllerComp.h>
#include <imtdeskgql/CRemoteAttachmentStorageComp.h>


/**
	ImtDeskGqlPck package
*/
namespace ImtDeskGqlPck
{


typedef imtdeskgql::CTicketCollectionControllerComp TicketCollectionController;
typedef imtdeskgql::CTicketCollectionDocumentServiceComp TicketCollectionDocumentService;
typedef imtdeskgql::CEntityContextTicketsControllerComp EntityContextTicketsController;
typedef imtdeskgql::CTicketNotificationProducerComp TicketNotificationProducer;
typedef imtdeskgql::CTaskCollectionControllerComp TaskCollectionController;
typedef imtdeskgql::CTaskControllerComp TaskController;
typedef imtdeskgql::CRemoteAttachmentStorageComp RemoteAttachmentStorage;


} // namespace ImtDeskGqlPck
