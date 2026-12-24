// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtserverapp/CEnableableParamRepresentationControllerComp.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/Settings.h>


// ACF includes
#include <iprm/IEnableableParam.h>


namespace imtserverapp
{


// protected methods

// reimplemented (imtserverapp::TJsonRepresentationControllerWrap<sdl::V1_0::imtbase::CEnableableParam>)

QByteArray CEnableableParamRepresentationControllerComp::GetTypeId() const
{
	return sdl::V1_0::imtbase::CParamTypeIds::ParamTypeIdsFields::EnableableParam.toUtf8();
}


bool CEnableableParamRepresentationControllerComp::IsModelSupported(const istd::IChangeable &dataModel) const
{
	const iprm::IEnableableParam* enableableParamPtr = dynamic_cast<const iprm::IEnableableParam*>(&dataModel);

	return enableableParamPtr != nullptr;
}


bool CEnableableParamRepresentationControllerComp::GetSdlRepresentationFromDataModel(
			sdl::V1_0::imtbase::CEnableableParam& sdlRepresentation,
			const istd::IChangeable& dataModel,
			const iprm::IParamsSet* /*paramsPtr*/) const
{
	const iprm::IEnableableParam* enableableParamPtr = dynamic_cast<const iprm::IEnableableParam*>(&dataModel);
	Q_ASSERT(enableableParamPtr != nullptr);
	if (enableableParamPtr == nullptr){
		return false;
	}

	bool isEnabled = enableableParamPtr->IsEnabled();
	sdlRepresentation.value = isEnabled;

	return true;
}


bool CEnableableParamRepresentationControllerComp::GetDataModelFromSdlRepresentation(
			istd::IChangeable& dataModel,
			const sdl::V1_0::imtbase::CEnableableParam& sdlRepresentation) const
{
	iprm::IEnableableParam* enableableParamPtr = dynamic_cast<iprm::IEnableableParam*>(&dataModel);
	Q_ASSERT(enableableParamPtr != nullptr);
	if (enableableParamPtr == nullptr){
		return false;
	}

	if (!sdlRepresentation.value.has_value()){
		return false;
	}

	// The same state is kept also by a model whose state is fixed (SetEnabled() refuses any state)
	const bool isEnabled = *sdlRepresentation.value;
	if (enableableParamPtr->IsEnabled() == isEnabled){
		return true;
	}

	// A refusal, e.g. by the schema of imtsettings::CScriptedEnableableParamComp
	return enableableParamPtr->SetEnabled(isEnabled);
}


// The value missing in the representation is refused by the check, not only when it is applied: the caller gets the
// reason (e.g. the import of a configurator)
bool CEnableableParamRepresentationControllerComp::CheckSdlRepresentation(
			const sdl::V1_0::imtbase::CEnableableParam& sdlRepresentation,
			const istd::IChangeable& /*dataModel*/,
			QString& errorMessage,
			const iprm::IParamsSet* paramsPtr) const
{
	if (!sdlRepresentation.value){
		errorMessage = TranslateMessage(QT_TRANSLATE_NOOP("SettingsValidation", "The value is missing"), paramsPtr);

		return false;
	}

	return true;
}


} // namespace imtserverapp


