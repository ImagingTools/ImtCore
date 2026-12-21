// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

/**
	\file imt2dgql.h
	\brief Main header file for the imt2dgql module - GraphQL API of the 2D graphics
*/

/**
	\namespace imt2dgql
	\brief GraphQL API of the 2D graphics (imt2d)

	\section imt2dgql_overview Overview

	- \b CImageTileControllerComp — handles the queries GetTiledImageSource and GetImageTiles
	  (Sdl/imt2d/1.0/ImageTiles.sdl): the tiles of the resolution pyramid of large images
	  for the QML TiledImageShape2d.
	- \b CCalibrationControllerComp — handles GetCalibration, TransformPositions and MeasureDistances
	  (Sdl/imt2d/1.0/CalibrationMeasurement.sdl): calibrations for the display and exact measurements with the
	  original calibrations.

	\section imt2dgql_related Related Modules
	- \b imt2d — tile generator (CBitmapTileGenerator, CBitmapTileService), SDL converters,
	  CCalibrationMeasurements
	- \b imtcontrols (QML) — GraphicsView, TiledImageShape2d, GraphicsCalibration2d
	- \b imtguigql (QML) — GqlImageTileLoader
*/
namespace imt2dgql {}
