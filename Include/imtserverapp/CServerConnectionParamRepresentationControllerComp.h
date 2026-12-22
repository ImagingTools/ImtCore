// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <ilog/TLoggerCompWrap.h>
#include <imtserverapp/TJsonRepresentationControllerWrap.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/Settings_fwd.h>


namespace imtserverapp
{


class CServerConnectionParamRepresentationControllerComp:
			public ilog::CLoggerComponentBase,
			public imtserverapp::TJsonRepresentationControllerWrap<sdl::V1_0::imtbase::CServerConnectionParam>
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CServerConnectionParamRepresentationControllerComp)
		I_REGISTER_INTERFACE(IJsonRepresentationController);
		I_ASSIGN(m_translationManagerCompPtr, "TranslationManager", "Translation manager of the texts of a refusal", false, "TranslationManager");
	I_END_COMPONENT;

protected:
	// reimplemented (imtserverapp::TJsonRepresentationControllerWrap<sdl::V1_0::imtbase::CServerConnectionParam>)
	virtual QByteArray GetTypeId() const override;
	virtual bool IsModelSupported(const istd::IChangeable& dataModel) const override;
	virtual bool GetSdlRepresentationFromDataModel(
				sdl::V1_0::imtbase::CServerConnectionParam& sdlRepresentation,
				const istd::IChangeable& dataModel,
				const iprm::IParamsSet* paramsPtr = nullptr) const override;
	virtual bool GetDataModelFromSdlRepresentation(
				istd::IChangeable& dataModel,
				const sdl::V1_0::imtbase::CServerConnectionParam& sdlRepresentation) const override;
	virtual bool CheckSdlRepresentation(
				const sdl::V1_0::imtbase::CServerConnectionParam& sdlRepresentation,
				const istd::IChangeable& dataModel,
				QString& errorMessage,
				const iprm::IParamsSet* paramsPtr) const override;
	virtual const iqt::ITranslationManager* GetTranslationManager() const override;

private:
	I_REF(iqt::ITranslationManager, m_translationManagerCompPtr);
};


} // namespace imtserverapp


