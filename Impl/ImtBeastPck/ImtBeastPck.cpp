// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "ImtBeastPck.h"


// ACF includes
#include <icomp/export.h>


namespace ImtBeastPck
{


I_EXPORT_PACKAGE(
			"ImtBeastPck",
			"Optional server component package on Boost.Beast: HTTP and WebSocket on one port",
			IM_PROJECT("\"ImagingTools Core Framework\"") IM_COMPANY("ImagingTools"));

I_EXPORT_COMPONENT(
			BeastServer,
			"Server for HTTP and WebSocket on one port",
			"HTTP WebSocket Connection Server Beast Asio");


} // namespace ImtBeastPck


