// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtserverapp/CParamSetRepresentationController.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/Settings.h>


// ACF includes
#include <istd/CChangeGroup.h>
#include <iser/CMemoryReadArchive.h>
#include <iser/CMemoryWriteArchive.h>
#include <iprm/CParamsSet.h>
#include <iprm/IIdParam.h>
#include <iprm/IParamsInfoProvider.h>
#include <iprm/TParamsPtr.h>
#include <iqt/iqt.h>

// ImtCore includes
#include <imtauth/IUserInfo.h>


namespace imtserverapp
{


namespace
{


/// The params in the order the set declares them (e.g. ParametersId of a composed set), the others after them by ID
QByteArrayList GetOrderedParamIds(const iprm::IParamsSet& paramsSet)
{
	QByteArrayList retVal;

	iprm::IParamsSet::Ids remainingIds = paramsSet.GetParamIds();

	const iprm::CParamsSet* declaredSetPtr = dynamic_cast<const iprm::CParamsSet*>(&paramsSet);
	if (declaredSetPtr != nullptr){
		const iprm::CParamsSet::ParameterInfos& parameterInfos = declaredSetPtr->GetParameterInfos();
		for (int index = 0; index < parameterInfos.GetCount(); ++index){
			const QByteArray& parameterId = parameterInfos.GetAt(index)->parameterId;
			if (remainingIds.remove(parameterId)){
				retVal.append(parameterId);
			}
		}
	}

	QByteArrayList otherIds = remainingIds.values();
	std::sort(otherIds.begin(), otherIds.end());
	retVal.append(otherIds);

	return retVal;
}


QByteArray GetLanguageId(const iprm::IParamsSet* paramsPtr)
{
	if (paramsPtr == nullptr){
		return QByteArray();
	}

	iprm::TParamsPtr<iprm::IIdParam> languageParamPtr(paramsPtr, "LanguageParam", false);

	return languageParamPtr.IsValid() ? languageParamPtr->GetId() : QByteArray();
}


} // anonymous namespace


// protected methods

// reimplemented (imtserverapp::TJsonRepresentationControllerWrap<sdl::V1_0::imtbase::CParamsSet>)

QByteArray CParamSetRepresentationController::GetTypeId() const
{
	return sdl::V1_0::imtbase::CParamTypeIds::ParamTypeIdsFields::ParamsSet.toUtf8();
}


bool CParamSetRepresentationController::IsModelSupported(const istd::IChangeable& dataModel) const
{
	const iprm::IParamsSet* paramsSetPtr = dynamic_cast<const iprm::IParamsSet*>(&dataModel);

	return paramsSetPtr != nullptr;
}


bool CParamSetRepresentationController::GetSdlRepresentationFromDataModel(
			sdl::V1_0::imtbase::CParamsSet& sdlRepresentation,
			const istd::IChangeable& dataModel,
			const iprm::IParamsSet* paramsPtr) const
{
	const iprm::IParamsSet* paramsSetPtr = dynamic_cast<const iprm::IParamsSet*>(&dataModel);
	Q_ASSERT(paramsSetPtr != nullptr);
	if (paramsSetPtr == nullptr){
		return false;
	}

	const QByteArray languageId = GetLanguageId(paramsPtr);

	const QByteArrayList parameterIds = GetOrderedParamIds(*paramsSetPtr);

	imtsdl::TElementList<sdl::V1_0::imtbase::CParameter> parameterList;

	for (const QByteArray& parameterId : std::as_const(parameterIds)){
		if (parameterId.contains('/')){
			continue;
		}

		const iser::ISerializable* parameterPtr = paramsSetPtr->GetParameter(parameterId);
		if (parameterPtr == nullptr){
			continue;
		}

		QByteArray typeId;
		QJsonObject parameterRepresentation;

		// a registered (e.g. custom) sub-controller for this specific type takes priority over generic nested paramset handling
		const IJsonRepresentationController* subControllerPtr = GetRepresentationController(*parameterPtr);
		if (subControllerPtr != nullptr){
			typeId = subControllerPtr->GetTypeId();

			if (!subControllerPtr->GetRepresentationFromDataModel(*parameterPtr, parameterRepresentation, paramsPtr)){
				return false;
			}
		}
		else{
			const iprm::IParamsSet* subParamsSetPtr = dynamic_cast<const iprm::IParamsSet*>(parameterPtr);
			if (subParamsSetPtr == nullptr){
				continue;
			}

			sdl::V1_0::imtbase::CParamsSet subRepresentation;
			if (!GetSdlRepresentationFromDataModel(subRepresentation, *subParamsSetPtr, paramsPtr)){
				return false;
			}

			// a nested set without any representable parameter has nothing to show or edit
			if (subRepresentation.parameters->isEmpty()){
				continue;
			}

			if (!subRepresentation.WriteToJsonObject(parameterRepresentation)){
				return false;
			}

			typeId = GetTypeId();
		}

		sdl::V1_0::imtbase::CParameter parameter;
		QJsonDocument jsonDocument(parameterRepresentation);

		parameter.data = jsonDocument.toJson(QJsonDocument::Compact);

		parameter.id = parameterId;
		parameter.typeId = typeId;

		QString name;
		QString description;
		GetParameterTexts(*paramsSetPtr, parameterId, languageId, name, description);

		parameter.name = name;
		parameter.description = description;

		parameterList << parameter;
	}

	sdlRepresentation.parameters = parameterList;

	return true;
}


bool CParamSetRepresentationController::GetDataModelFromSdlRepresentation(
			istd::IChangeable& dataModel,
			const sdl::V1_0::imtbase::CParamsSet& sdlRepresentation) const
{
	iprm::IParamsSet* paramsSetPtr = dynamic_cast<iprm::IParamsSet*>(&dataModel);
	Q_ASSERT(paramsSetPtr != nullptr);
	if (paramsSetPtr == nullptr){
		return false;
	}

	QString errorMessage;
	if (!CheckParamsSet(sdlRepresentation, *paramsSetPtr, errorMessage, nullptr)){
		return false;
	}

	istd::CChangeGroup changeGroup(&dataModel);

	ParameterBackups backups;
	if (!ApplyParamsSet(sdlRepresentation, *paramsSetPtr, backups)){
		RestoreParameters(backups);

		return false;
	}

	return true;
}


// reimplemented (imtserverapp::IJsonRepresentationValidator)

bool CParamSetRepresentationController::CheckRepresentation(
			const QJsonObject& representation,
			const istd::IChangeable& dataModel,
			QString& errorMessage,
			const iprm::IParamsSet* paramsPtr) const
{
	const iprm::IParamsSet* paramsSetPtr = dynamic_cast<const iprm::IParamsSet*>(&dataModel);
	if (paramsSetPtr == nullptr){
		errorMessage = TranslateMessage(QT_TRANSLATE_NOOP("SettingsValidation", "The parameters cannot be changed"), paramsPtr);

		return false;
	}

	sdl::V1_0::imtbase::CParamsSet sdlRepresentation;
	if (!sdlRepresentation.ReadFromJsonObject(representation)){
		errorMessage = TranslateMessage(QT_TRANSLATE_NOOP("SettingsValidation", "The data are invalid or incomplete"), paramsPtr);

		return false;
	}

	return CheckParamsSet(sdlRepresentation, *paramsSetPtr, errorMessage, paramsPtr);
}


// private methods

const IJsonRepresentationController* CParamSetRepresentationController::GetRepresentationController(
			const istd::IChangeable& dataModel) const
{
	for (const IJsonRepresentationController* controllerPtr : m_representationControllers){
		if (controllerPtr != nullptr && controllerPtr->IsModelSupported(dataModel)){
			return controllerPtr;
		}
	}

	return nullptr;
}


void CParamSetRepresentationController::GetParameterTexts(
			const iprm::IParamsSet& paramsSet,
			const QByteArray& parameterId,
			const QByteArray& languageId,
			QString& name,
			QString& description) const
{
	const iprm::IParamsInfoProvider* paramsInfoProviderPtr = paramsSet.GetParamsInfoProvider();
	if (paramsInfoProviderPtr != nullptr){
		std::unique_ptr<iprm::IParamsInfoProvider::ParamInfo> paramInfoPtr = paramsInfoProviderPtr->GetParamInfo(parameterId);
		if (paramInfoPtr){
			name = paramInfoPtr->name;
			description = paramInfoPtr->description;
		}
	}

	// Without a language of the request the texts stay English, not the language of the server
	if ((m_translationManagerPtr != nullptr) && !languageId.isEmpty()){
		name = iqt::GetTranslation(m_translationManagerPtr, name.toUtf8(), languageId, "Attribute");
		description = iqt::GetTranslation(m_translationManagerPtr, description.toUtf8(), languageId, "Attribute");
	}
}


bool CParamSetRepresentationController::CheckParamsSet(
			const sdl::V1_0::imtbase::CParamsSet& sdlRepresentation,
			const iprm::IParamsSet& paramsSet,
			QString& errorMessage,
			const iprm::IParamsSet* paramsPtr) const
{
	if (!sdlRepresentation.parameters){
		errorMessage = TranslateMessage(QT_TRANSLATE_NOOP("SettingsValidation", "The list of parameters is missing"), paramsPtr);

		return false;
	}

	const QByteArray languageId = GetLanguageId(paramsPtr);
	const iprm::IParamsSet::Ids editableIds = paramsSet.GetParamIds(true);

	QSet<QByteArray> checkedIds;

	for (const istd::TNullableValue<sdl::V1_0::imtbase::CParameter>& parameter : std::as_const(*sdlRepresentation.parameters)){
		if (!parameter.HasValue() || !parameter->id || parameter->id->isEmpty()){
			if (!m_areUnknownParamsRefused){
				continue;
			}

			errorMessage = TranslateMessage(QT_TRANSLATE_NOOP("SettingsValidation", "A parameter has no ID"), paramsPtr);

			return false;
		}

		const QByteArray parameterId = *parameter->id;

		QString name;
		QString description;
		GetParameterTexts(paramsSet, parameterId, languageId, name, description);
		if (name.isEmpty()){
			name = QString::fromUtf8(parameterId);
		}

		if (m_areUnknownParamsRefused && checkedIds.contains(parameterId)){
			errorMessage = TranslateMessage(QT_TRANSLATE_NOOP("SettingsValidation", "%1: the parameter is given twice"), paramsPtr).arg(name);

			return false;
		}

		checkedIds.insert(parameterId);

		const iser::ISerializable* parameterPtr = paramsSet.GetParameter(parameterId);
		if ((parameterPtr == nullptr) || parameterId.contains('/')){
			if (!m_areUnknownParamsRefused){
				continue;
			}

			errorMessage = TranslateMessage(QT_TRANSLATE_NOOP("SettingsValidation", "%1: unknown parameter"), paramsPtr).arg(name);

			return false;
		}

		// A parameter that cannot be edited is only shown; it is left as it is
		if (!editableIds.contains(parameterId)){
			continue;
		}

		const QJsonDocument document = QJsonDocument::fromJson(parameter->data ? parameter->data->toUtf8() : QByteArray());
		if (!document.isObject()){
			errorMessage = TranslateMessage(QT_TRANSLATE_NOOP("SettingsValidation", "%1: the data are invalid"), paramsPtr).arg(name);

			return false;
		}

		QString subErrorMessage;

		const IJsonRepresentationController* subControllerPtr = GetRepresentationController(*parameterPtr);
		if (subControllerPtr != nullptr){
			const IJsonRepresentationValidator* validatorPtr = dynamic_cast<const IJsonRepresentationValidator*>(subControllerPtr);
			if ((validatorPtr != nullptr) && !validatorPtr->CheckRepresentation(document.object(), *parameterPtr, subErrorMessage, paramsPtr)){
				const bool isSet = subControllerPtr->GetTypeId() == GetTypeId();
				errorMessage = (isSet ? QStringLiteral("%1 / %2") : QStringLiteral("%1: %2")).arg(name, subErrorMessage);

				return false;
			}

			continue;
		}

		const iprm::IParamsSet* subParamsSetPtr = dynamic_cast<const iprm::IParamsSet*>(parameterPtr);
		if (subParamsSetPtr == nullptr){
			errorMessage = TranslateMessage(QT_TRANSLATE_NOOP("SettingsValidation", "%1: the parameter cannot be changed"), paramsPtr).arg(name);

			return false;
		}

		sdl::V1_0::imtbase::CParamsSet subRepresentation;
		if (!subRepresentation.ReadFromJsonObject(document.object())){
			errorMessage = TranslateMessage(QT_TRANSLATE_NOOP("SettingsValidation", "%1: the data are invalid or incomplete"), paramsPtr).arg(name);

			return false;
		}

		if (!CheckParamsSet(subRepresentation, *subParamsSetPtr, subErrorMessage, paramsPtr)){
			errorMessage = QStringLiteral("%1 / %2").arg(name, subErrorMessage);

			return false;
		}
	}

	return true;
}


bool CParamSetRepresentationController::ApplyParamsSet(
			const sdl::V1_0::imtbase::CParamsSet& sdlRepresentation,
			iprm::IParamsSet& paramsSet,
			ParameterBackups& backups) const
{
	if (!sdlRepresentation.parameters){
		return false;
	}

	for (const istd::TNullableValue<sdl::V1_0::imtbase::CParameter>& parameter : std::as_const(*sdlRepresentation.parameters)){
		if (!parameter.HasValue() || !parameter->id){
			continue;
		}

		iser::ISerializable* parameterPtr = paramsSet.GetEditableParameter(*parameter->id);
		if (parameterPtr == nullptr){
			continue;
		}

		const QJsonDocument document = QJsonDocument::fromJson(parameter->data ? parameter->data->toUtf8() : QByteArray());
		if (!document.isObject()){
			return false;
		}

		// a registered (e.g. custom) sub-controller for this specific type takes priority over generic nested paramset handling
		const IJsonRepresentationController* subControllerPtr = GetRepresentationController(*parameterPtr);
		if (subControllerPtr != nullptr){
			if (!BackupParameter(*parameterPtr, backups)){
				return false;
			}

			if (!subControllerPtr->GetDataModelFromRepresentation(document.object(), *parameterPtr)){
				return false;
			}

			continue;
		}

		iprm::IParamsSet* subParamsSetPtr = dynamic_cast<iprm::IParamsSet*>(parameterPtr);
		if (subParamsSetPtr == nullptr){
			return false;
		}

		sdl::V1_0::imtbase::CParamsSet subRepresentation;
		if (!subRepresentation.ReadFromJsonObject(document.object())){
			return false;
		}

		if (!ApplyParamsSet(subRepresentation, *subParamsSetPtr, backups)){
			return false;
		}
	}

	return true;
}


bool CParamSetRepresentationController::BackupParameter(iser::ISerializable& parameter, ParameterBackups& backups)
{
	ParameterBackup backup;
	backup.parameterPtr = &parameter;
	// A copy keeps also values that are not serialized, e.g. a secret; the archive is used if the copy cannot be restored
	backup.copyPtr = parameter.CloneMe();

	iser::CMemoryWriteArchive archive;
	if (parameter.Serialize(archive)){
		backup.archiveData = QByteArray(static_cast<const char*>(archive.GetBuffer()), archive.GetBufferSize());
	}

	if (!backup.copyPtr && backup.archiveData.isEmpty()){
		return false;
	}

	backups.push_back(std::move(backup));

	return true;
}


void CParamSetRepresentationController::RestoreParameters(ParameterBackups& backups)
{
	for (auto iter = backups.rbegin(); iter != backups.rend(); ++iter){
		if (iter->copyPtr && iter->parameterPtr->CopyFrom(*iter->copyPtr)){
			continue;
		}

		if (!iter->archiveData.isEmpty()){
			iser::CMemoryReadArchive archive(iter->archiveData.constData(), int(iter->archiveData.size()));
			iter->parameterPtr->Serialize(archive);
		}
	}

	backups.clear();
}

bool CParamSetRepresentationController::RegisterSubController(const imtserverapp::IJsonRepresentationController& controller) const
{
	if (m_representationControllers.contains(&controller)){
		return false;
	}

	m_representationControllers << &controller;

	return true;
}


void CParamSetRepresentationController::SetTranslationManager(iqt::ITranslationManager* translationManagerPtr)
{
	m_translationManagerPtr = translationManagerPtr;
}


void CParamSetRepresentationController::SetUnknownParamsRefused(bool isRefused)
{
	m_areUnknownParamsRefused = isRefused;
}


} // namespace imtserverapp


