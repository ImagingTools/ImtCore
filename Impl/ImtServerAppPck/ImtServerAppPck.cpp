// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "ImtServerAppPck.h"


// ACF includes
#include <icomp/export.h>


namespace ImtServerAppPck
{


I_EXPORT_PACKAGE(
			"ImtServerAppPck",
			"Server Application component package",
			IM_PROJECT("\"ImagingTools Core Framework\"") IM_COMPANY("ImagingTools"));

I_EXPORT_COMPONENT(
			TableViewParamRepresentationController,
			"Table view param representation controller",
			"Table View Param Representation Controller");

I_EXPORT_COMPONENT(
			GuiElementModel,
			"Based gui model",
			"Gui Model");

I_EXPORT_COMPONENT(
			GuiElementContainer,
			"Gui element container",
			"Gui Model Container Joiner");

I_EXPORT_COMPONENT(
			GuiElementModelRepresentationController,
			"Gui element model representation controller",
			"Gui Element Model Representation Controller");

I_EXPORT_COMPONENT(
			GuiElementContainerRepresentationController,
			"Gui element container representation controller",
			"Gui Element Container Representation Controller");

I_EXPORT_COMPONENT(
			PageGuiElementModelRepresentationController,
			"Page gui element model representation controller",
			"Page Gui Element Model Representation Controller");

I_EXPORT_COMPONENT(
			FileNameParamRepresentationController,
			"File name param representation controller",
			"FileName Param Representation Controller");

I_EXPORT_COMPONENT(
			BackupSettingsRepresentationController,
			"Backup settings representation controller",
			"Backup Settings Representation Controller");

I_EXPORT_COMPONENT(
			SchedulerParamsRepresentationController,
			"Scheduler params representation controller",
			"Scheduler Params Representation Controller");

I_EXPORT_COMPONENT(
			IntegerParamRepresentationController,
			"Integer param representation controller",
			"Integer Param Representation Controller");

I_EXPORT_COMPONENT(
			DoubleParamRepresentationController,
			"Double param representation controller",
			"Double Param Representation Controller");

I_EXPORT_COMPONENT(
			PasswordParamRepresentationController,
			"Password param representation controller",
			"Password Param Representation Controller");

I_EXPORT_COMPONENT(
			SecretTextParamRepresentationController,
			"Representation of a secret text parameter that never discloses the stored value",
			"Secret Text Param Representation Controller Password API Key");

I_EXPORT_COMPONENT(
			SecretParamRepresentationController,
			"Secret (e.g. password) representation controller that never gives the value, only whether it is set",
			"Secret Param Representation Controller Password Write-only");

I_EXPORT_COMPONENT(
			ConstrainedIntegerParamRepresentationController,
			"Whole number in the limits of its constraints, representation controller",
			"Constrained Integer Param Representation Controller");

I_EXPORT_COMPONENT(
			ParamSetRepresentationController,
			"ParamSet representation controller",
			"ParamsSet Controller Parameter");

I_EXPORT_COMPONENT(
			TextParamRepresentationController,
			"Text param representation controller",
			"Text Param Representation Controller");

I_EXPORT_COMPONENT(
			UrlParamRepresentationController,
			"URL param representation controller",
			"URL Param Representation Controller");

I_EXPORT_COMPONENT(
			SelectionParamRepresentationController,
			"Selection param representation controller",
			"Selection Param Representation Controller")

I_EXPORT_COMPONENT(
			DatabaseAccessSettingsRepresentationController,
			"Database access settings representation controller",
			"Settings Database Client Server Representation Controller")

I_EXPORT_COMPONENT(
			PageBasedGuiRepresentationController,
			"Page based gui representation controller",
			"Model Gui Representation Controller")

I_EXPORT_COMPONENT(
			GuiElementRepresentationController,
			"Gui element based representation controller",
			"Model Gui Representation Controller Based")

I_EXPORT_COMPONENT(
			SingleCommandPermissionsProvider,
			"SingleCommandPermissionsProvider",
			"Single Command Permissions Provider");

I_EXPORT_COMPONENT(
			CommandPermissionsProviderJoiner,
			"CommandPermissionsProviderJoiner",
			"Command Permissions Provider Joiner Comp");

I_EXPORT_COMPONENT(
			RepresentationControllerFactory,
			"Representation controller factory",
			"Processing Representation Controller Factory");

I_EXPORT_COMPONENT(
			ServerLogDataProvider,
			"Component for providing the server log",
			"Server Log Provider");

I_EXPORT_COMPONENT(
			RemoteBinaryDataProvider,
			"File of another server taken from its files endpoint",
			"Remote Binary Data Provider File Log");

I_EXPORT_COMPONENT(
			EnableableParamRepresentationController,
			"Enableable param representation controller",
			"Enableable Param Representation Controller");

I_EXPORT_COMPONENT(
			ServerConnectionParamRepresentationController,
			"Server connection param representation controller",
			"Server Connection Param Representation Controller");

I_EXPORT_COMPONENT(
			CollectionImportParamRepresentationController,
			"Collection import param representation controller",
			"Collection Import Param Representation Controller");

I_EXPORT_COMPONENT(
			IdParamRepresentationController,
			"Id param representation controller",
			"ID Param Representation Controller");

I_EXPORT_COMPONENT(
			ParamsRepresentationController,
			"Params representation controller",
			"Params Representation Controller");

I_EXPORT_COMPONENT(
			PageGuiElementModel,
			"Page based model",
			"Page Based Model");

I_EXPORT_COMPONENT(
			ObserverQml,
			"Observer QuickObject",
			"Observer qml quickobject");

I_EXPORT_COMPONENT(
			SecretStoreQmlController,
			"Secret store maintenance for the QML of a configurator",
			"Secret Store QML Controller");

I_EXPORT_COMPONENT(
			SettingsCommandLineHandler,
			"Export and import of the settings of a configurator on the command line",
			"Settings Command Line Export Import Configurator");

I_EXPORT_COMPONENT(
			FeaturePackageRepresentationController,
			"Controller for feature package representation",
			"FeaturePackage Package Features Controller Representation");

I_EXPORT_COMPONENT(
			GqlObjectCollectionDelegate,
			"GraphQl based delegate for object collection",
			"GraphQl Gql Object Collection Delegate");

I_EXPORT_COMPONENT(
			SystemStatus,
			"System status",
			"System Status");

I_EXPORT_COMPONENT(
			ComplexCollectionFilterRepresentationController,
			"Complex collection filter representation controller",
			"Complex Collection Filter Representation Controller");

I_EXPORT_COMPONENT(
			DocumentFilterRepresentationController,
			"Document collection filter representation controller",
			"Document Collection Filter Representation Controller");

I_EXPORT_COMPONENT(
			DocumentIdFilterRepresentationController,
			"Document ID filter representation controller",
			"Document ID Filter Representation Controller");

I_EXPORT_COMPONENT(
			ObjectIdFilterRepresentationController,
			"Object ID filter representation controller",
			"Object ID Filter Representation Controller");

I_EXPORT_COMPONENT(
			TimeFilterParamRepresentationController,
			"Time filter param representation controller",
			"Time Filter Param Representation Controller");


} // namespace ImtServerAppPck


