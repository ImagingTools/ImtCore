// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <istd/TRange.h>

// ImtCore includes
#include <imtserverapp/TJsonRepresentationControllerWrap.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/Settings_fwd.h>


namespace imeas
{
	class INumericValue;
}


namespace imtserverapp
{


/**
	Edits a whole number (imeas::INumericValue with one value and constraints of precision 0) in the limits of its
	constraints (ConstrainedIntegerParam). A value out of the limits is refused.
*/
class CConstrainedIntegerParamRepresentationControllerComp:
			public ilog::CLoggerComponentBase,
			public TJsonRepresentationControllerWrap<sdl::V1_0::imtbase::CConstrainedIntegerParam>
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CConstrainedIntegerParamRepresentationControllerComp)
		I_REGISTER_INTERFACE(IJsonRepresentationController);
		I_ASSIGN(m_translationManagerCompPtr, "TranslationManager", "Translation manager of the texts of a refusal", false, "TranslationManager");
	I_END_COMPONENT;

protected:
	// reimplemented (TJsonRepresentationControllerWrap<sdl::V1_0::imtbase::CConstrainedIntegerParam>)
	virtual QByteArray GetTypeId() const override;
	virtual bool IsModelSupported(const istd::IChangeable& dataModel) const override;
	virtual bool GetSdlRepresentationFromDataModel(
				sdl::V1_0::imtbase::CConstrainedIntegerParam& sdlRepresentation,
				const istd::IChangeable& dataModel,
				const iprm::IParamsSet* paramsPtr = nullptr) const override;
	virtual bool GetDataModelFromSdlRepresentation(
				istd::IChangeable& dataModel,
				const sdl::V1_0::imtbase::CConstrainedIntegerParam& sdlRepresentation) const override;
	virtual bool CheckSdlRepresentation(
				const sdl::V1_0::imtbase::CConstrainedIntegerParam& sdlRepresentation,
				const istd::IChangeable& dataModel,
				QString& errorMessage,
				const iprm::IParamsSet* paramsPtr) const override;
	virtual const iqt::ITranslationManager* GetTranslationManager() const override;

private:
	I_REF(iqt::ITranslationManager, m_translationManagerCompPtr);
	/// Limits of a whole number; false if the value is no such number
	static bool GetIntegerRange(const imeas::INumericValue& numericValue, istd::CRange& range);
};


} // namespace imtserverapp


