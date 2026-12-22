// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <ilog/TLoggerCompWrap.h>
#include <imtserverapp/TJsonRepresentationControllerWrap.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/Settings_fwd.h>


namespace imtserverapp
{


class CSchedulerParamsRepresentationControllerComp:
			public ilog::CLoggerComponentBase,
			public TJsonRepresentationControllerWrap<sdl::V1_0::imtbase::CSchedulerParam>
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CSchedulerParamsRepresentationControllerComp)
		I_REGISTER_INTERFACE(IJsonRepresentationController);
		I_ASSIGN(m_dateFormatAttrPtr, "DateFormat", "Date format", false, "dd-MM-yyyy HH:mm");
		I_ASSIGN(m_translationManagerCompPtr, "TranslationManager", "Translation manager of the texts of a refusal", false, "TranslationManager");
	I_END_COMPONENT;


protected:
	// reimplemented (TJsonRepresentationControllerWrap<sdl::V1_0::imtbase::CSchedulerParam>)
	virtual QByteArray GetTypeId() const override;
	virtual bool IsModelSupported(const istd::IChangeable &dataModel) const override;
	virtual bool GetSdlRepresentationFromDataModel(
				sdl::V1_0::imtbase::CSchedulerParam& sdlRepresentation,
				const istd::IChangeable& dataModel,
				const iprm::IParamsSet* paramsPtr = nullptr) const override;
	virtual bool GetDataModelFromSdlRepresentation(
				istd::IChangeable& dataModel,
				const sdl::V1_0::imtbase::CSchedulerParam& sdlRepresentation) const override;
	virtual bool CheckSdlRepresentation(
				const sdl::V1_0::imtbase::CSchedulerParam& sdlRepresentation,
				const istd::IChangeable& dataModel,
				QString& errorMessage,
				const iprm::IParamsSet* paramsPtr) const override;
	virtual const iqt::ITranslationManager* GetTranslationManager() const override;

private:
	I_REF(iqt::ITranslationManager, m_translationManagerCompPtr);
	I_ATTR(QString, m_dateFormatAttrPtr);
};


} // namespace imtserverapp


