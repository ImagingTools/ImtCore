// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtserverapp/CObjectIdFilterRepresentationController.h>


// ImtCore includes
#include <imtcol/IObjectIdFilter.h>


namespace imtserverapp
{


// public methods

CObjectIdFilterRepresentationController::CObjectIdFilterRepresentationController()
{
	m_modelId = imtcol::IObjectIdFilter::PARAM_ID;
	m_name = QStringLiteral("Object ID Filter");
	m_description = QStringLiteral("Selection of the objects by their IDs");
}


// reimplemented (imtserverapp::TJsonRepresentationControllerWrap<sdl::V1_0::imtbase::CObjectIdFilter>)

QByteArray CObjectIdFilterRepresentationController::GetTypeId() const
{
	return imtcol::IObjectIdFilter::PARAM_ID;
}


bool CObjectIdFilterRepresentationController::IsModelSupported(const istd::IChangeable& dataModel) const
{
	return dynamic_cast<const imtcol::IObjectIdFilter*>(&dataModel) != nullptr;
}


bool CObjectIdFilterRepresentationController::GetSdlRepresentationFromDataModel(
			sdl::V1_0::imtbase::CObjectIdFilter& sdlRepresentation,
			const istd::IChangeable& dataModel,
			const iprm::IParamsSet* /*paramsPtr*/) const
{
	const imtcol::IObjectIdFilter* objectIdFilterPtr = dynamic_cast<const imtcol::IObjectIdFilter*>(&dataModel);
	if (objectIdFilterPtr == nullptr){
		return false;
	}

	sdlRepresentation.objectIds.Emplace().FromList(objectIdFilterPtr->GetObjectIds());

	switch (objectIdFilterPtr->GetConditionType()){
	case imtcol::IObjectIdFilter::CT_IN:
		sdlRepresentation.conditionType = sdl::V1_0::imtbase::ObjectIdConditionType::In;
		break;

	case imtcol::IObjectIdFilter::CT_NOT_IN:
		sdlRepresentation.conditionType = sdl::V1_0::imtbase::ObjectIdConditionType::NotIn;
		break;
	}

	return true;
}


bool CObjectIdFilterRepresentationController::GetDataModelFromSdlRepresentation(
			istd::IChangeable& dataModel,
			const sdl::V1_0::imtbase::CObjectIdFilter& sdlRepresentation) const
{
	imtcol::IObjectIdFilter* objectIdFilterPtr = dynamic_cast<imtcol::IObjectIdFilter*>(&dataModel);
	if (objectIdFilterPtr == nullptr){
		return false;
	}

	if (sdlRepresentation.objectIds){
		objectIdFilterPtr->SetObjectIds(sdlRepresentation.objectIds->ToList());
	}

	if (!sdlRepresentation.conditionType){
		return true;
	}

	switch (*sdlRepresentation.conditionType){
	case sdl::V1_0::imtbase::ObjectIdConditionType::In:
		objectIdFilterPtr->SetConditionType(imtcol::IObjectIdFilter::CT_IN);
		break;

	case sdl::V1_0::imtbase::ObjectIdConditionType::NotIn:
		objectIdFilterPtr->SetConditionType(imtcol::IObjectIdFilter::CT_NOT_IN);
		break;
	}

	return true;
}


} // namespace imtserverapp

