// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

// Qt includes
#include <QtCore/QMap>


/**
	Namespace containing the REST API on top of the servers of imthttp: servlets, limits of the requests, upload and
	download of files.
	This package is system independent.
*/
namespace imtrest
{
typedef QMap<QByteArray,QByteArray> QueryParams;

} // namespace imtrest


