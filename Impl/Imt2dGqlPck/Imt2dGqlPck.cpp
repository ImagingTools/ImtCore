// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "Imt2dGqlPck.h"


// ACF includes
#include <icomp/export.h>


namespace Imt2dGqlPck
{


I_EXPORT_PACKAGE(
			"Imt2dGqlPck",
			"2D graphics GraphQL controller component package",
			IM_PROJECT("\"ImagingTools Core Framework\"") IM_COMPANY("ImagingTools") "GraphQL");

I_EXPORT_COMPONENT(
			ImageTileController,
			"Tiles of the resolution pyramid of large images (GetTiledImageSource, GetImageTiles)",
			"Image Tile Pyramid Controller");

I_EXPORT_COMPONENT(
			CalibrationController,
			"Calibrations for the display and exact measurements (GetCalibration, TransformPositions, MeasureDistances)",
			"Calibration Measurement Controller");


} // namespace Imt2dGqlPck


