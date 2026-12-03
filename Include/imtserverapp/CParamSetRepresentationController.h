// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtserverapp/TJsonRepresentationControllerWrap.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/Settings.h>


namespace imtserverapp
{


class CParamSetRepresentationController: public imtserverapp::TJsonRepresentationControllerWrap<sdl::V1_0::imtbase::CParamsSet>
{
public:
	// reimplemented (imtserverapp::TJsonRepresentationControllerWrap<sdl::V1_0::imtbase::CParamsSet>)
	virtual QByteArray GetTypeId() const override;
	virtual bool IsModelSupported(const istd::IChangeable& dataModel) const override;
	virtual bool GetSdlRepresentationFromDataModel(
				sdl::V1_0::imtbase::CParamsSet& sdlRepresentation,
				const istd::IChangeable& dataModel,
				const iprm::IParamsSet* paramsPtr = nullptr) const override;
	virtual bool GetDataModelFromSdlRepresentation(
				istd::IChangeable& dataModel,
				const sdl::V1_0::imtbase::CParamsSet& sdlRepresentation) const override;

	bool RegisterSubController(const imtserverapp::IJsonRepresentationController& controller) const;

	/**
		Controller of one parameter, e.g. a password editor for a text parameter. \c paramPath is the path of the
		parameter from the represented set, its ID and the IDs of the sets it is nested in, separated by '/'
		(e.g. Security/PasswordPolicy/MinPasswordLength). It takes precedence over the controllers of the types.
	*/
	bool RegisterParamController(const QByteArray& paramPath, const imtserverapp::IJsonRepresentationController& controller) const;

	void SetTranslationManager(iqt::ITranslationManager* translationManagerPtr);

private:
	bool GetSdlRepresentationOfSet(
				sdl::V1_0::imtbase::CParamsSet& sdlRepresentation,
				const iprm::IParamsSet& paramsSet,
				const QByteArray& setPath,
				const iprm::IParamsSet* paramsPtr) const;
	bool SetSetFromSdlRepresentation(
				iprm::IParamsSet& paramsSet,
				const sdl::V1_0::imtbase::CParamsSet& sdlRepresentation,
				const QByteArray& setPath) const;
	const IJsonRepresentationController* GetRepresentationController(const QByteArray& paramPath, const istd::IChangeable& dataModel) const;

private:
	mutable QList<const IJsonRepresentationController*> m_representationControllers;
	mutable QMap<QByteArray, const IJsonRepresentationController*> m_paramControllers;
};


} // namespace imtserverapp


