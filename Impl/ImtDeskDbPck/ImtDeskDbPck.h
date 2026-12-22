// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtdeskdb/CSupportTicketDbDelegateComp.h>
#include <imtdeskdb/CTaskDbDelegateComp.h>
#include <imtdeskdb/CTicketActionDbDelegateComp.h>
#include <imtdeskdb/CEntityReferenceStorageComp.h>


/**
	ImtDeskDbPck package
*/
namespace ImtDeskDbPck
{


typedef imtdeskdb::CSupportTicketDbDelegateComp SupportTicketDbDelegate;
typedef imtdeskdb::CTaskDbDelegateComp TaskDbDelegate;
typedef imtdeskdb::CTicketActionDbDelegateComp TicketActionDbDelegate;
typedef imtdeskdb::CEntityReferenceStorageComp EntityReferenceStorage;


} // namespace ImtDeskDbPck
