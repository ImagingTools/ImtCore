// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtserverapp/CSelectionParamRepresentationControllerComp.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/Settings.h>


// ACF includes
#include <iprm/ISelectionParam.h>
#include <iprm/IIdParam.h>
#include <iprm/TParamsPtr.h>
#include <iqt/iqt.h>


namespace imtserverapp
{


// protected methods

// reimplemented (imtserverapp::TJsonRepresentationControllerWrap<sdl::V1_0::imtbase::CSelectionParam>)

QByteArray CSelectionParamRepresentationControllerComp::GetTypeId() const
{
	return sdl::V1_0::imtbase::CParamTypeIds::ParamTypeIdsFields::SelectionParam.toUtf8();
}


bool CSelectionParamRepresentationControllerComp::IsModelSupported(const istd::IChangeable& dataModel) const
{
	const iprm::ISelectionParam* selectionParamPtr = dynamic_cast<const iprm::ISelectionParam*>(&dataModel);

	return selectionParamPtr != nullptr;
}


bool CSelectionParamRepresentationControllerComp::GetSdlRepresentationFromDataModel(
			sdl::V1_0::imtbase::CSelectionParam& sdlRepresentation,
			const istd::IChangeable& dataModel,
			const iprm::IParamsSet* paramsPtr) const
{
	const iprm::ISelectionParam* selectionParamPtr = dynamic_cast<const iprm::ISelectionParam*>(&dataModel);
	Q_ASSERT(selectionParamPtr != nullptr);
	if (selectionParamPtr == nullptr){
		return false;
	}

	// Option names come from the compositions, so they are translated like the parameter names.
	QByteArray languageId;
	if (paramsPtr != nullptr){
		iprm::TParamsPtr<iprm::IIdParam> languageParamPtr(paramsPtr, "LanguageParam", false);
		if (languageParamPtr.IsValid()){
			languageId = languageParamPtr->GetId();
		}
	}

	imtsdl::TElementList<sdl::V1_0::imtbase::COption> optionList;

	const iprm::IOptionsList* optionListPtr = selectionParamPtr->GetSelectionConstraints();
	if (optionListPtr != nullptr){
		for (int i = 0; i < optionListPtr->GetOptionsCount(); ++i){
			sdl::V1_0::imtbase::COption option;
			option.id = optionListPtr->GetOptionId(i);
			QString optionName = optionListPtr->GetOptionName(i);
			if (m_translationManagerCompPtr.IsValid() && !languageId.isEmpty()){
				optionName = QString::fromUtf8(iqt::GetTranslation(m_translationManagerCompPtr.GetPtr(), optionName.toUtf8(), languageId, "Attribute"));
			}
			option.name = optionName;
			option.description = optionListPtr->GetOptionDescription(i);
			option.enabled = optionListPtr->IsOptionEnabled(i);

			optionList << option;
		}
	}

	sdl::V1_0::imtbase::COptionsList optionsList;
	optionsList.options = optionList;

	int selectedIndex = selectionParamPtr->GetSelectedOptionIndex();
	sdlRepresentation.selectedIndex = selectedIndex;
	sdlRepresentation.constraints = optionsList;

	return true;
}


bool CSelectionParamRepresentationControllerComp::GetDataModelFromSdlRepresentation(
			istd::IChangeable& dataModel,
			const sdl::V1_0::imtbase::CSelectionParam& sdlRepresentation) const
{
	iprm::ISelectionParam* selectionParamPtr = dynamic_cast<iprm::ISelectionParam*>(&dataModel);
	Q_ASSERT(selectionParamPtr != nullptr);
	if (selectionParamPtr == nullptr){
		return false;
	}

	if (!sdlRepresentation.selectedIndex){
		return false;
	}

	// The same selection is kept also by a model whose selection is fixed (SetSelectedOptionIndex() refuses any index)
	const int selectedIndex = *sdlRepresentation.selectedIndex;
	if (selectionParamPtr->GetSelectedOptionIndex() == selectedIndex){
		return true;
	}

	// A refusal, e.g. of a disabled option or by the schema of imtsettings::CScriptedSelectionParamComp
	return selectionParamPtr->SetSelectedOptionIndex(selectedIndex);
}


bool CSelectionParamRepresentationControllerComp::CheckSdlRepresentation(
			const sdl::V1_0::imtbase::CSelectionParam& sdlRepresentation,
			const istd::IChangeable& dataModel,
			QString& errorMessage,
			const iprm::IParamsSet* paramsPtr) const
{
	const iprm::ISelectionParam* selectionParamPtr = dynamic_cast<const iprm::ISelectionParam*>(&dataModel);
	if (selectionParamPtr == nullptr){
		errorMessage = TranslateMessage(QT_TRANSLATE_NOOP("SettingsValidation", "The parameter cannot be changed"), paramsPtr);

		return false;
	}

	if (!sdlRepresentation.selectedIndex){
		errorMessage = TranslateMessage(QT_TRANSLATE_NOOP("SettingsValidation", "No option is selected"), paramsPtr);

		return false;
	}

	const int selectedIndex = *sdlRepresentation.selectedIndex;
	const iprm::IOptionsList* optionListPtr = selectionParamPtr->GetSelectionConstraints();
	const bool isOutOfOptions = (optionListPtr != nullptr) && (selectedIndex >= optionListPtr->GetOptionsCount());
	if ((selectedIndex < iprm::ISelectionParam::NO_SELECTION) || isOutOfOptions){
		errorMessage = TranslateMessage(QT_TRANSLATE_NOOP("SettingsValidation", "The selected option %1 does not exist"), paramsPtr).arg(selectedIndex);

		return false;
	}

	return true;
}


const iqt::ITranslationManager* CSelectionParamRepresentationControllerComp::GetTranslationManager() const
{
	return m_translationManagerCompPtr.GetPtr();
}


} // namespace imtserverapp


