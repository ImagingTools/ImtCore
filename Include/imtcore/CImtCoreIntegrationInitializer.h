// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/qglobal.h>


Q_ALWAYS_INLINE static void ImtCoreInitIntegrationSqlResources()
{
	Q_INIT_RESOURCE(imtintegrationdb);
}


Q_ALWAYS_INLINE static void ImtCoreInitIntegrationQmlResources()
{
	Q_INIT_RESOURCE(imtintegrationguiqml);

	Q_INIT_RESOURCE(imtintegrationExternalServicesSdl);
}


