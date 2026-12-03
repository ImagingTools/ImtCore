// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <ilog/TLoggerCompWrap.h>
#include <imtserverapp/TJsonRepresentationControllerWrap.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/Settings_fwd.h>


namespace imtserverapp
{


/**
	Edits a whole number kept in a text parameter (iprm::ITextParam) as a number with optional limits
	(ConstrainedIntegerParam). A value that is no whole number or out of the limits is refused.
*/
class CIntegerTextParamRepresentationControllerComp:
			public ilog::CLoggerComponentBase,
			public TJsonRepresentationControllerWrap<sdl::V1_0::imtbase::CConstrainedIntegerParam>
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CIntegerTextParamRepresentationControllerComp)
		I_REGISTER_INTERFACE(IJsonRepresentationController);
		I_ASSIGN(m_minValueAttrPtr, "MinValue", "Smallest allowed value; without it there is no lower limit", false, 0);
		I_ASSIGN(m_maxValueAttrPtr, "MaxValue", "Largest allowed value; without it there is no upper limit", false, 0);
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

private:
	bool IsInLimits(int value) const;

private:
	I_ATTR(int, m_minValueAttrPtr);
	I_ATTR(int, m_maxValueAttrPtr);
};


} // namespace imtserverapp


