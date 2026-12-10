// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdb/ISqlTenantBindingDelegate.h>


namespace imtdb
{


const QByteArray ISqlTenantBindingDelegate::s_entityIdColumn = QByteArrayLiteral("EntityId");
const QByteArray ISqlTenantBindingDelegate::s_tenantIdColumn = QByteArrayLiteral("TenantId");
const QByteArray ISqlTenantBindingDelegate::s_tenantTypeColumn = QByteArrayLiteral("TenantType");
const QByteArray ISqlTenantBindingDelegate::s_createdByUserIdColumn = QByteArrayLiteral("CreatedByUserId");


} // namespace imtdb


