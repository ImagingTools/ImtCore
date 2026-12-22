// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtserverapp/CSecretParamRepresentationControllerComp.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/Settings.h>


// ACF includes
#include <iprm/ITextParam.h>

// ImtCore includes
#include <imtcrypt/ISecretParam.h>


namespace imtserverapp
{


// protected methods

// reimplemented (TJsonRepresentationControllerWrap<sdl::V1_0::imtbase::CSecretParam>)

QByteArray CSecretParamRepresentationControllerComp::GetTypeId() const
{
	return sdl::V1_0::imtbase::CParamTypeIds::ParamTypeIdsFields::SecretParam.toUtf8();
}


bool CSecretParamRepresentationControllerComp::IsModelSupported(const istd::IChangeable& dataModel) const
{
	return (dynamic_cast<const imtcrypt::ISecretParam*>(&dataModel) != nullptr) && (dynamic_cast<const iprm::ITextParam*>(&dataModel) != nullptr);
}


bool CSecretParamRepresentationControllerComp::GetSdlRepresentationFromDataModel(
			sdl::V1_0::imtbase::CSecretParam& sdlRepresentation,
			const istd::IChangeable& dataModel,
			const iprm::IParamsSet* /*paramsPtr*/) const
{
	const iprm::ITextParam* textParamPtr = dynamic_cast<const iprm::ITextParam*>(&dataModel);
	Q_ASSERT(textParamPtr != nullptr);
	if (textParamPtr == nullptr){
		return false;
	}

	sdlRepresentation.isSet = !textParamPtr->GetText().isEmpty();
	sdlRepresentation.text = QString();

	return true;
}


bool CSecretParamRepresentationControllerComp::GetDataModelFromSdlRepresentation(
			istd::IChangeable& dataModel,
			const sdl::V1_0::imtbase::CSecretParam& sdlRepresentation) const
{
	iprm::ITextParam* textParamPtr = dynamic_cast<iprm::ITextParam*>(&dataModel);
	Q_ASSERT(textParamPtr != nullptr);
	if (textParamPtr == nullptr){
		return false;
	}

	if (!sdlRepresentation.text || sdlRepresentation.text->isEmpty()){
		return true;
	}

	const QString text = *sdlRepresentation.text;
	textParamPtr->SetText(text);

	// A secret store that refuses the value does not change the parameter
	if (textParamPtr->GetText() != text){
		SendErrorMessage(0, QStringLiteral("The secret could not be stored"), "CSecretParamRepresentationControllerComp");

		return false;
	}

	return true;
}


} // namespace imtserverapp


