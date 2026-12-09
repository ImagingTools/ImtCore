// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <iqt/ITranslationManager.h>

// ImtCore includes
#include <imtserverapp/IJsonRepresentationController.h>
#include <imtserverapp/IJsonRepresentationValidator.h>


namespace imtserverapp
{


template<class SdlClass>
class TJsonRepresentationControllerWrap:
			virtual public IJsonRepresentationController,
			virtual public IJsonRepresentationValidator
{
public:
	virtual RepresentationInfo GetRepresentationInfo() const override;
	virtual bool GetRepresentationFromDataModel(
				const istd::IChangeable& dataModel,
				QJsonObject& representation,
				const iprm::IParamsSet* paramsPtr = nullptr) const override;
	virtual bool GetDataModelFromRepresentation(
				const QJsonObject& representation,
				istd::IChangeable& dataModel) const override;

	// reimplemented (IJsonRepresentationValidator)
	virtual bool CheckRepresentation(
				const QJsonObject& representation,
				const istd::IChangeable& dataModel,
				QString& errorMessage,
				const iprm::IParamsSet* paramsPtr = nullptr) const override;

protected:
	/**
		Check of the values of a representation that could be read, without a change of the data model.
		The default accepts every value; a controller with limits refuses the values out of them.
		\param errorMessage	Reason of a refusal, readable by the user, without the name of the parameter
	*/
	virtual bool CheckSdlRepresentation(
				const SdlClass& sdlRepresentation,
				const istd::IChangeable& dataModel,
				QString& errorMessage) const;

	virtual bool GetSdlRepresentationFromDataModel(SdlClass& sdlRepresentation, const istd::IChangeable& dataModel, const iprm::IParamsSet* paramsPtr = nullptr) const = 0;
	virtual bool GetDataModelFromSdlRepresentation(istd::IChangeable& dataModel, const SdlClass& sdlRepresentation) const = 0;

protected:
	QByteArray m_modelId;
	QString m_name;
	QString m_description;
	iqt::ITranslationManager* m_translationManagerPtr = nullptr;
};


template<class SdlClass>
IJsonRepresentationController::RepresentationInfo TJsonRepresentationControllerWrap<SdlClass>::GetRepresentationInfo() const
{
	RepresentationInfo representationInfo;
	representationInfo.modelId = m_modelId;
	representationInfo.name = m_name;
	representationInfo.description = m_description;

	return representationInfo;
}


template<class SdlClass>
bool TJsonRepresentationControllerWrap<SdlClass>::GetRepresentationFromDataModel(
			const istd::IChangeable& dataModel,
			QJsonObject& representation,
			const iprm::IParamsSet* paramsPtr) const
{
	if (!IsModelSupported(dataModel)){
		return false;
	}

	SdlClass sdlClass;
	if (!GetSdlRepresentationFromDataModel(sdlClass, dataModel, paramsPtr)){
		return false;
	}

	return sdlClass.WriteToJsonObject(representation);
}


template<class SdlClass>
bool TJsonRepresentationControllerWrap<SdlClass>::GetDataModelFromRepresentation(
			const QJsonObject& representation,
			istd::IChangeable& dataModel) const
{
	if (!IsModelSupported(dataModel)){
		return false;
	}

	SdlClass sdlClass;
	if (!sdlClass.ReadFromJsonObject(representation)){
		return false;
	}

	QString errorMessage;
	if (!CheckSdlRepresentation(sdlClass, dataModel, errorMessage)){
		return false;
	}

	return GetDataModelFromSdlRepresentation(dataModel, sdlClass);
}


template<class SdlClass>
bool TJsonRepresentationControllerWrap<SdlClass>::CheckRepresentation(
			const QJsonObject& representation,
			const istd::IChangeable& dataModel,
			QString& errorMessage,
			const iprm::IParamsSet* /*paramsPtr*/) const
{
	if (!IsModelSupported(dataModel)){
		errorMessage = QStringLiteral("The parameter cannot be changed");

		return false;
	}

	SdlClass sdlClass;
	if (!sdlClass.ReadFromJsonObject(representation)){
		errorMessage = QStringLiteral("The data are invalid or incomplete");

		return false;
	}

	return CheckSdlRepresentation(sdlClass, dataModel, errorMessage);
}


template<class SdlClass>
bool TJsonRepresentationControllerWrap<SdlClass>::CheckSdlRepresentation(
			const SdlClass& /*sdlRepresentation*/,
			const istd::IChangeable& /*dataModel*/,
			QString& /*errorMessage*/) const
{
	return true;
}


} // namespace imtserverapp


