#include "ControlsGalleryGqlPck.h"


// ACF includes
#include <icomp/export.h>


namespace ControlsGalleryGqlPck
{


I_EXPORT_PACKAGE(
		"ControlsGalleryGqlPck",
		"ControlsGallery management Gql-component package",
		IM_PROJECT("\"ImagingTools Core Framework\"") IM_COMPANY("ImagingTools"));

I_EXPORT_COMPONENT(
		ContactInfoCollectionController,
		"Contact info collection controller",
		"Contact Info Collection Controller");

I_EXPORT_COMPONENT(
		ContactInfoMetaInfoDelegate,
		"Contact info meta info delegate",
		"ContactInfo Meta Info Delegate");

I_EXPORT_COMPONENT(
		ContactInfoCollectionDocumentService,
		"Contact info collection document manager",
		"Contact Info Collection Document Manager");

I_EXPORT_COMPONENT(
		ParamsSetTestController,
		"Params set test controller",
		"ParamsSet Test Controller");

I_EXPORT_COMPONENT(
		GalleryGqlContextCreator,
		"GraphQL context creator of the gallery, every request is made by the built-in administrator",
		"Gallery GraphQL Context Creator");


} // namespace ControlsGalleryGqlPck


