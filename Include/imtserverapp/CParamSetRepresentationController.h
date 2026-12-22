// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtserverapp/TJsonRepresentationControllerWrap.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/Settings.h>


namespace imtserverapp
{


/**
	Representation of a set of parameters; every parameter is represented by the registered sub-controller that supports it.
	A change is made in two phases: the whole representation is checked first (IJsonRepresentationValidator), and only
	then applied in one change group of the set, so the observers get one notification. If a parameter still cannot be
	applied, the parameters changed before it are restored. A parameter that the set does not allow to edit is left as it
	is. A parameter that the set does not know is ignored, or refused if SetUnknownParamsRefused is set.
*/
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

	// reimplemented (imtserverapp::IJsonRepresentationValidator)
	virtual bool CheckRepresentation(
				const QJsonObject& representation,
				const istd::IChangeable& dataModel,
				QString& errorMessage,
				const iprm::IParamsSet* paramsPtr = nullptr) const override;

	bool RegisterSubController(const imtserverapp::IJsonRepresentationController& controller) const;

	void SetTranslationManager(iqt::ITranslationManager* translationManagerPtr);

	/**
		Refuse a change that has a parameter the set does not know, or a parameter without ID or given twice.
		Without it (the default) such parameters are ignored, e.g. filters of a collection that a client sends to every collection.
	*/
	void SetUnknownParamsRefused(bool isRefused);

private:
	struct ParameterBackup
	{
		iser::ISerializable* parameterPtr = nullptr;
		istd::IChangeableUniquePtr copyPtr;
		QByteArray archiveData;
	};
	typedef std::vector<ParameterBackup> ParameterBackups;

	const IJsonRepresentationController* GetRepresentationController(const istd::IChangeable& dataModel) const;
	void GetParameterTexts(
				const iprm::IParamsSet& paramsSet,
				const QByteArray& parameterId,
				const QByteArray& languageId,
				QString& name,
				QString& description) const;
	bool CheckParamsSet(
				const sdl::V1_0::imtbase::CParamsSet& sdlRepresentation,
				const iprm::IParamsSet& paramsSet,
				QString& errorMessage,
				const iprm::IParamsSet* paramsPtr) const;
	bool ApplyParamsSet(
				const sdl::V1_0::imtbase::CParamsSet& sdlRepresentation,
				iprm::IParamsSet& paramsSet,
				ParameterBackups& backups) const;
	static bool BackupParameter(iser::ISerializable& parameter, ParameterBackups& backups);
	static void RestoreParameters(ParameterBackups& backups);

private:
	mutable QList<const IJsonRepresentationController*> m_representationControllers;
	bool m_areUnknownParamsRefused = false;
};


} // namespace imtserverapp


