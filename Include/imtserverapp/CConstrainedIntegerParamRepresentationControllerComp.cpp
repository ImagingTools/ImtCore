// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtserverapp/CConstrainedIntegerParamRepresentationControllerComp.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/Settings.h>


// Qt includes
#include <QtCore/QtMath>

// ACF includes
#include <imath/IUnitInfo.h>

// ACF-Solutions includes
#include <imeas/INumericConstraints.h>
#include <imeas/INumericValue.h>


namespace imtserverapp
{


// protected methods

// reimplemented (TJsonRepresentationControllerWrap<sdl::V1_0::imtbase::CConstrainedIntegerParam>)

QByteArray CConstrainedIntegerParamRepresentationControllerComp::GetTypeId() const
{
	return sdl::V1_0::imtbase::CParamTypeIds::ParamTypeIdsFields::ConstrainedIntegerParam.toUtf8();
}


bool CConstrainedIntegerParamRepresentationControllerComp::IsModelSupported(const istd::IChangeable& dataModel) const
{
	const imeas::INumericValue* numericValuePtr = dynamic_cast<const imeas::INumericValue*>(&dataModel);
	if (numericValuePtr == nullptr){
		return false;
	}

	istd::CRange range;

	return GetIntegerRange(*numericValuePtr, range);
}


bool CConstrainedIntegerParamRepresentationControllerComp::GetSdlRepresentationFromDataModel(
			sdl::V1_0::imtbase::CConstrainedIntegerParam& sdlRepresentation,
			const istd::IChangeable& dataModel,
			const iprm::IParamsSet* /*paramsPtr*/) const
{
	const imeas::INumericValue* numericValuePtr = dynamic_cast<const imeas::INumericValue*>(&dataModel);
	Q_ASSERT(numericValuePtr != nullptr);
	if (numericValuePtr == nullptr){
		return false;
	}

	istd::CRange range;
	if (!GetIntegerRange(*numericValuePtr, range)){
		return false;
	}

	sdlRepresentation.value = qRound(numericValuePtr->GetValues()[0]);

	sdl::V1_0::imtbase::CIntegerParam minValue;
	minValue.value = qRound(range.GetMinValue());
	sdlRepresentation.minValue = minValue;

	sdl::V1_0::imtbase::CIntegerParam maxValue;
	maxValue.value = qRound(range.GetMaxValue());
	sdlRepresentation.maxValue = maxValue;

	return true;
}


bool CConstrainedIntegerParamRepresentationControllerComp::GetDataModelFromSdlRepresentation(
			istd::IChangeable& dataModel,
			const sdl::V1_0::imtbase::CConstrainedIntegerParam& sdlRepresentation) const
{
	imeas::INumericValue* numericValuePtr = dynamic_cast<imeas::INumericValue*>(&dataModel);
	Q_ASSERT(numericValuePtr != nullptr);
	if (numericValuePtr == nullptr){
		return false;
	}

	istd::CRange range;
	if (!GetIntegerRange(*numericValuePtr, range) || !sdlRepresentation.value){
		return false;
	}

	imath::CVarVector values = numericValuePtr->GetValues();
	values[0] = *sdlRepresentation.value;

	return numericValuePtr->SetValues(values);
}


bool CConstrainedIntegerParamRepresentationControllerComp::CheckSdlRepresentation(
			const sdl::V1_0::imtbase::CConstrainedIntegerParam& sdlRepresentation,
			const istd::IChangeable& dataModel,
			QString& errorMessage,
			const iprm::IParamsSet* paramsPtr) const
{
	const imeas::INumericValue* numericValuePtr = dynamic_cast<const imeas::INumericValue*>(&dataModel);
	istd::CRange range;
	if ((numericValuePtr == nullptr) || !GetIntegerRange(*numericValuePtr, range)){
		errorMessage = TranslateMessage(QT_TRANSLATE_NOOP("SettingsValidation", "The parameter cannot be changed"), paramsPtr);

		return false;
	}

	if (!sdlRepresentation.value){
		errorMessage = TranslateMessage(QT_TRANSLATE_NOOP("SettingsValidation", "The value is missing"), paramsPtr);

		return false;
	}

	const int value = *sdlRepresentation.value;
	if (!range.Contains(value)){
		errorMessage = TranslateMessage(QT_TRANSLATE_NOOP("SettingsValidation", "%1 is out of the allowed limits %2...%3"), paramsPtr)
					.arg(value)
					.arg(qRound(range.GetMinValue()))
					.arg(qRound(range.GetMaxValue()));

		return false;
	}

	return true;
}


const iqt::ITranslationManager* CConstrainedIntegerParamRepresentationControllerComp::GetTranslationManager() const
{
	return m_translationManagerCompPtr.GetPtr();
}


// private static methods

bool CConstrainedIntegerParamRepresentationControllerComp::GetIntegerRange(const imeas::INumericValue& numericValue, istd::CRange& range)
{
	if (numericValue.GetValues().GetElementsCount() != 1){
		return false;
	}

	const imeas::INumericConstraints* constraintsPtr = numericValue.GetNumericConstraints();
	if (constraintsPtr == nullptr){
		return false;
	}

	const imath::IUnitInfo* unitInfoPtr = constraintsPtr->GetNumericValueUnitInfo(0);
	if ((unitInfoPtr == nullptr) || (unitInfoPtr->GetValueManip().GetPrecision() != 0)){
		return false;
	}

	range = unitInfoPtr->GetValueRange();

	return true;
}


} // namespace imtserverapp


