// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtserverapp/CParamSetRepresentationController.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/Settings.h>


// ACF includes
#include <iprm/CParamsSet.h>
#include <iprm/IIdParam.h>
#include <iprm/IParamsInfoProvider.h>
#include <iprm/TParamsPtr.h>
#include <iqt/iqt.h>

// ImtCore includes
#include <imtauth/IUserInfo.h>


namespace imtserverapp
{


namespace
{


/// The params in the order the set declares them (e.g. ParametersId of a composed set), the others after them by ID
QByteArrayList GetOrderedParamIds(const iprm::IParamsSet& paramsSet)
{
	QByteArrayList retVal;

	iprm::IParamsSet::Ids remainingIds = paramsSet.GetParamIds();

	const iprm::CParamsSet* declaredSetPtr = dynamic_cast<const iprm::CParamsSet*>(&paramsSet);
	if (declaredSetPtr != nullptr){
		const iprm::CParamsSet::ParameterInfos& parameterInfos = declaredSetPtr->GetParameterInfos();
		for (int index = 0; index < parameterInfos.GetCount(); ++index){
			const QByteArray& parameterId = parameterInfos.GetAt(index)->parameterId;
			if (remainingIds.remove(parameterId)){
				retVal.append(parameterId);
			}
		}
	}

	QByteArrayList otherIds = remainingIds.values();
	std::sort(otherIds.begin(), otherIds.end());
	retVal.append(otherIds);

	return retVal;
}


} // anonymous namespace


// protected methods

// reimplemented (imtserverapp::TJsonRepresentationControllerWrap<sdl::V1_0::imtbase::CParamsSet>)

QByteArray CParamSetRepresentationController::GetTypeId() const
{
	return sdl::V1_0::imtbase::CParamTypeIds::ParamTypeIdsFields::ParamsSet.toUtf8();
}


bool CParamSetRepresentationController::IsModelSupported(const istd::IChangeable& dataModel) const
{
	const iprm::IParamsSet* paramsSetPtr = dynamic_cast<const iprm::IParamsSet*>(&dataModel);

	return paramsSetPtr != nullptr;
}


bool CParamSetRepresentationController::GetSdlRepresentationFromDataModel(
			sdl::V1_0::imtbase::CParamsSet& sdlRepresentation,
			const istd::IChangeable& dataModel,
			const iprm::IParamsSet* paramsPtr) const
{
	const iprm::IParamsSet* paramsSetPtr = dynamic_cast<const iprm::IParamsSet*>(&dataModel);
	Q_ASSERT(paramsSetPtr != nullptr);
	if (paramsSetPtr == nullptr){
		return false;
	}

	return GetSdlRepresentationOfSet(sdlRepresentation, *paramsSetPtr, QByteArray(), paramsPtr);
}


bool CParamSetRepresentationController::GetDataModelFromSdlRepresentation(
			istd::IChangeable& dataModel,
			const sdl::V1_0::imtbase::CParamsSet& sdlRepresentation) const
{
	iprm::IParamsSet* paramsSetPtr = dynamic_cast<iprm::IParamsSet*>(&dataModel);
	Q_ASSERT(paramsSetPtr != nullptr);
	if (paramsSetPtr == nullptr){
		return false;
	}

	return SetSetFromSdlRepresentation(*paramsSetPtr, sdlRepresentation, QByteArray());
}


bool CParamSetRepresentationController::RegisterSubController(const imtserverapp::IJsonRepresentationController& controller) const
{
	if (m_representationControllers.contains(&controller)){
		return false;
	}

	m_representationControllers << &controller;

	return true;
}


bool CParamSetRepresentationController::RegisterParamController(const QByteArray& paramPath, const imtserverapp::IJsonRepresentationController& controller) const
{
	if (paramPath.isEmpty() || m_paramControllers.contains(paramPath)){
		return false;
	}

	m_paramControllers.insert(paramPath, &controller);

	return true;
}


void CParamSetRepresentationController::SetTranslationManager(iqt::ITranslationManager* translationManagerPtr)
{
	m_translationManagerPtr = translationManagerPtr;
}


// private methods

bool CParamSetRepresentationController::GetSdlRepresentationOfSet(
			sdl::V1_0::imtbase::CParamsSet& sdlRepresentation,
			const iprm::IParamsSet& paramsSet,
			const QByteArray& setPath,
			const iprm::IParamsSet* paramsPtr) const
{
	const iprm::IParamsSet* paramsSetPtr = &paramsSet;

	QByteArray languageId;
	if (paramsPtr != nullptr){
		iprm::TParamsPtr<iprm::IIdParam> languageParamPtr(paramsPtr, "LanguageParam");
		if (languageParamPtr.IsValid()){
			languageId = languageParamPtr->GetId();
		}
	}

	const QByteArrayList parameterIds = GetOrderedParamIds(*paramsSetPtr);

	imtsdl::TElementList<sdl::V1_0::imtbase::CParameter> parameterList;

	const iprm::IParamsInfoProvider* paramsInfoProviderPtr = paramsSetPtr->GetParamsInfoProvider();
	for (const QByteArray& parameterId : std::as_const(parameterIds)){
		if (parameterId.contains('/')){
			continue;
		}

		const iser::ISerializable* parameterPtr = paramsSetPtr->GetParameter(parameterId);
		if (parameterPtr == nullptr){
			continue;
		}

		QByteArray typeId;
		QJsonObject parameterRepresentation;

		const QByteArray paramPath = setPath.isEmpty() ? parameterId : setPath + '/' + parameterId;

		// a registered (e.g. custom) sub-controller for this specific type takes priority over generic nested paramset handling
		const IJsonRepresentationController* subControllerPtr = GetRepresentationController(paramPath, *parameterPtr);
		if (subControllerPtr != nullptr){
			typeId = subControllerPtr->GetTypeId();

			if (!subControllerPtr->GetRepresentationFromDataModel(*parameterPtr, parameterRepresentation, paramsPtr)){
				return false;
			}
		}
		else{
			const iprm::IParamsSet* subParamsSetPtr = dynamic_cast<const iprm::IParamsSet*>(parameterPtr);
			if (subParamsSetPtr == nullptr){
				continue;
			}

			sdl::V1_0::imtbase::CParamsSet subRepresentation;
			if (!GetSdlRepresentationOfSet(subRepresentation, *subParamsSetPtr, paramPath, paramsPtr)){
				return false;
			}

			// a nested set without any representable parameter has nothing to show or edit
			if (subRepresentation.parameters->isEmpty()){
				continue;
			}

			if (!subRepresentation.WriteToJsonObject(parameterRepresentation)){
				return false;
			}

			typeId = GetTypeId();
		}

		sdl::V1_0::imtbase::CParameter parameter;
		QJsonDocument jsonDocument(parameterRepresentation);

		parameter.data = jsonDocument.toJson(QJsonDocument::Compact);

		parameter.id = parameterId;
		parameter.typeId = typeId;

		QString name;
		QString description;

		if (paramsInfoProviderPtr != nullptr){
			std::unique_ptr<iprm::IParamsInfoProvider::ParamInfo> paramInfoPtr = paramsInfoProviderPtr->GetParamInfo(parameterId);
			if (paramInfoPtr){
				name = paramInfoPtr->name;
				description = paramInfoPtr->description;
			}
		}

		if (m_translationManagerPtr != nullptr){
			name = iqt::GetTranslation(m_translationManagerPtr, name.toUtf8(), languageId, "Attribute");
			description = iqt::GetTranslation(m_translationManagerPtr, description.toUtf8(), languageId, "Attribute");
		}

		parameter.name = name;
		parameter.description = description;

		parameterList << parameter;
	}

	sdlRepresentation.parameters = parameterList;

	return true;
}


bool CParamSetRepresentationController::SetSetFromSdlRepresentation(
			iprm::IParamsSet& paramsSet,
			const sdl::V1_0::imtbase::CParamsSet& sdlRepresentation,
			const QByteArray& setPath) const
{
	if (!sdlRepresentation.parameters){
		return false;
	}

	imtsdl::TElementList<sdl::V1_0::imtbase::CParameter> parameters = *sdlRepresentation.parameters;

	for (const istd::TNullableValue<sdl::V1_0::imtbase::CParameter>& parameter : parameters){
		if (!parameter->id){
			continue;
		}

		const QByteArray parameterId = *parameter->id;
		iser::ISerializable* parameterPtr = paramsSet.GetEditableParameter(parameterId);
		if (parameterPtr == nullptr){
			continue;
		}

		QString parameterData;
		if (parameter->data){
			parameterData = *parameter->data;
		}

		QJsonDocument document = QJsonDocument::fromJson(parameterData.toUtf8());
		if (document.isNull()){
			return false;
		}

		if (!document.isObject()){
			return false;
		}

		const QByteArray paramPath = setPath.isEmpty() ? parameterId : setPath + '/' + parameterId;

		// a registered (e.g. custom) sub-controller for this specific type takes priority over generic nested paramset handling
		const IJsonRepresentationController* subControllerPtr = GetRepresentationController(paramPath, *parameterPtr);
		if (subControllerPtr != nullptr){
			if (!subControllerPtr->GetDataModelFromRepresentation(document.object(), *parameterPtr)){
				return false;
			}
		}
		else{
			iprm::IParamsSet* subParamsSetPtr = dynamic_cast<iprm::IParamsSet*>(parameterPtr);
			if (subParamsSetPtr == nullptr){
				return false;
			}

			sdl::V1_0::imtbase::CParamsSet subRepresentation;
			if (!subRepresentation.ReadFromJsonObject(document.object())){
				return false;
			}

			if (!SetSetFromSdlRepresentation(*subParamsSetPtr, subRepresentation, paramPath)){
				return false;
			}
		}
	}

	return true;
}


const IJsonRepresentationController* CParamSetRepresentationController::GetRepresentationController(
			const QByteArray& paramPath,
			const istd::IChangeable& dataModel) const
{
	const IJsonRepresentationController* paramControllerPtr = m_paramControllers.value(paramPath, nullptr);
	if (paramControllerPtr != nullptr && paramControllerPtr->IsModelSupported(dataModel)){
		return paramControllerPtr;
	}

	for (const IJsonRepresentationController* controllerPtr : m_representationControllers){
		if (controllerPtr != nullptr && controllerPtr->IsModelSupported(dataModel)){
			return controllerPtr;
		}
	}

	return nullptr;
}


} // namespace imtserverapp


