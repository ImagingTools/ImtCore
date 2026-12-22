// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtserverapp/TJsonRepresentationControllerWrap.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/ObjectIdFilter.h>


namespace imtserverapp
{


/**
	Representation of the selection parameter "ObjectIdFilter" (imtcol::IObjectIdFilter).
*/
class CObjectIdFilterRepresentationController:
			public imtserverapp::TJsonRepresentationControllerWrap<sdl::V1_0::imtbase::CObjectIdFilter>
{
public:
	CObjectIdFilterRepresentationController();

	// reimplemented (imtserverapp::TJsonRepresentationControllerWrap<sdl::V1_0::imtbase::CObjectIdFilter>)
	virtual QByteArray GetTypeId() const override;
	virtual bool IsModelSupported(const istd::IChangeable& dataModel) const override;
	virtual bool GetSdlRepresentationFromDataModel(
				sdl::V1_0::imtbase::CObjectIdFilter& sdlRepresentation,
				const istd::IChangeable& dataModel,
				const iprm::IParamsSet* paramsPtr = nullptr) const override;
	virtual bool GetDataModelFromSdlRepresentation(
				istd::IChangeable& dataModel,
				const sdl::V1_0::imtbase::CObjectIdFilter& sdlRepresentation) const override;
};


} // namespace imtserverapp

