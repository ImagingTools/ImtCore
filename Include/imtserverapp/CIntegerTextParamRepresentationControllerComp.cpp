// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtserverapp/CIntegerTextParamRepresentationControllerComp.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/Settings.h>


// ACF includes
#include <iprm/ITextParam.h>


namespace imtserverapp
{


// protected methods

// reimplemented (TJsonRepresentationControllerWrap<sdl::V1_0::imtbase::CConstrainedIntegerParam>)

QByteArray CIntegerTextParamRepresentationControllerComp::GetTypeId() const
{
	return sdl::V1_0::imtbase::CParamTypeIds::ParamTypeIdsFields::ConstrainedIntegerParam.toUtf8();
}


bool CIntegerTextParamRepresentationControllerComp::IsModelSupported(const istd::IChangeable& dataModel) const
{
	const iprm::ITextParam* textParamPtr = dynamic_cast<const iprm::ITextParam*>(&dataModel);

	return textParamPtr != nullptr;
}


bool CIntegerTextParamRepresentationControllerComp::GetSdlRepresentationFromDataModel(
			sdl::V1_0::imtbase::CConstrainedIntegerParam& sdlRepresentation,
			const istd::IChangeable& dataModel,
			const iprm::IParamsSet* /*paramsPtr*/) const
{
	const iprm::ITextParam* textParamPtr = dynamic_cast<const iprm::ITextParam*>(&dataModel);
	Q_ASSERT(textParamPtr != nullptr);
	if (textParamPtr == nullptr){
		return false;
	}

	bool isNumber = false;
	int value = textParamPtr->GetText().trimmed().toInt(&isNumber);
	if (!isNumber){
		// a broken settings file must not hide the other settings: the editor shows the lower limit and saves a valid value
		SendWarningMessage(0, QStringLiteral("'%1' is no whole number").arg(textParamPtr->GetText()));

		value = m_minValueAttrPtr.IsValid() ? *m_minValueAttrPtr : 0;
	}

	sdlRepresentation.value = value;

	if (m_minValueAttrPtr.IsValid()){
		sdl::V1_0::imtbase::CIntegerParam minValue;
		minValue.value = *m_minValueAttrPtr;
		sdlRepresentation.minValue = minValue;
	}

	if (m_maxValueAttrPtr.IsValid()){
		sdl::V1_0::imtbase::CIntegerParam maxValue;
		maxValue.value = *m_maxValueAttrPtr;
		sdlRepresentation.maxValue = maxValue;
	}

	return true;
}


bool CIntegerTextParamRepresentationControllerComp::GetDataModelFromSdlRepresentation(
			istd::IChangeable& dataModel,
			const sdl::V1_0::imtbase::CConstrainedIntegerParam& sdlRepresentation) const
{
	iprm::ITextParam* textParamPtr = dynamic_cast<iprm::ITextParam*>(&dataModel);
	Q_ASSERT(textParamPtr != nullptr);
	if (textParamPtr == nullptr){
		return false;
	}

	if (!sdlRepresentation.value){
		return false;
	}

	const int value = *sdlRepresentation.value;
	if (!IsInLimits(value)){
		SendErrorMessage(0, QStringLiteral("%1 is out of the allowed limits").arg(value));

		return false;
	}

	textParamPtr->SetText(QString::number(value));

	return true;
}


// private methods

bool CIntegerTextParamRepresentationControllerComp::IsInLimits(int value) const
{
	if (m_minValueAttrPtr.IsValid() && value < *m_minValueAttrPtr){
		return false;
	}

	if (m_maxValueAttrPtr.IsValid() && value > *m_maxValueAttrPtr){
		return false;
	}

	return true;
}


} // namespace imtserverapp


