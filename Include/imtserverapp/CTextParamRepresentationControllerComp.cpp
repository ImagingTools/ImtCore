// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtserverapp/CTextParamRepresentationControllerComp.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/Settings.h>


// ACF includes
#include <iprm/ITextParam.h>

// ImtCore includes
#include <imtcrypt/ISecretParam.h>
#include <imtcrypt/ISecretTextParam.h>


namespace imtserverapp
{


// protected methods


// reimplemented (imtserverapp::TJsonRepresentationControllerWrap<sdl::V1_0::imtbase::CTextParam>)

QByteArray CTextParamRepresentationControllerComp::GetTypeId() const
{
	return sdl::V1_0::imtbase::CParamTypeIds::ParamTypeIdsFields::TextParam.toUtf8();
}


bool CTextParamRepresentationControllerComp::IsModelSupported(const istd::IChangeable& dataModel) const
{
	// A secret is never shown as plain text, whatever the order of the controllers in a set
	if (dynamic_cast<const imtcrypt::ISecretParam*>(&dataModel) != nullptr ||
			dynamic_cast<const imtcrypt::ISecretTextParam*>(&dataModel) != nullptr){
		return false;
	}

	const iprm::ITextParam* textParamPtr = dynamic_cast<const iprm::ITextParam*>(&dataModel);

	return textParamPtr != nullptr;
}


bool CTextParamRepresentationControllerComp::GetSdlRepresentationFromDataModel(
			sdl::V1_0::imtbase::CTextParam& sdlRepresentation,
			const istd::IChangeable& dataModel,
			const iprm::IParamsSet* /*paramsPtr*/) const
{
	const iprm::ITextParam* textParamPtr = dynamic_cast<const iprm::ITextParam*>(&dataModel);
	Q_ASSERT(textParamPtr != nullptr);
	if (textParamPtr == nullptr){
		return false;
	}

	QString text = textParamPtr->GetText();
	sdlRepresentation.text = text;

	return true;
}


bool CTextParamRepresentationControllerComp::GetDataModelFromSdlRepresentation(
			istd::IChangeable& dataModel,
			const sdl::V1_0::imtbase::CTextParam& sdlRepresentation) const
{
	iprm::ITextParam* textParamPtr = dynamic_cast<iprm::ITextParam*>(&dataModel);
	Q_ASSERT(textParamPtr != nullptr);
	if (textParamPtr == nullptr){
		return false;
	}

	if (!sdlRepresentation.text){
		return false;
	}

	QString text = *sdlRepresentation.text;
	textParamPtr->SetText(text);

	return true;
}


// The value missing in the representation is refused by the check, not only when it is applied: the caller gets the
// reason (e.g. the import of a configurator)
bool CTextParamRepresentationControllerComp::CheckSdlRepresentation(
			const sdl::V1_0::imtbase::CTextParam& sdlRepresentation,
			const istd::IChangeable& /*dataModel*/,
			QString& errorMessage,
			const iprm::IParamsSet* paramsPtr) const
{
	if (!sdlRepresentation.text){
		errorMessage = TranslateMessage(QT_TRANSLATE_NOOP("SettingsValidation", "The value is missing"), paramsPtr);

		return false;
	}

	return true;
}


} // namespace imtserverapp


