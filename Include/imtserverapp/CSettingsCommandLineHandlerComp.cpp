// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtserverapp/CSettingsCommandLineHandlerComp.h>


// Qt includes
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QSaveFile>

// ACF includes
#include <istd/CChangeGroup.h>

// ImtCore includes
#include <imtbase/CCommandLineTools.h>
#include <imtserverapp/IJsonRepresentationValidator.h>


namespace imtserverapp
{


namespace
{


const QString s_exportOption = QStringLiteral("--settings-export");
const QString s_importOption = QStringLiteral("--settings-import");


} // namespace


// reimplemented (imtbase::ICommandLineHandler)

bool CSettingsCommandLineHandlerComp::HandleCommandLine(const QStringList& arguments, int& exitCode)
{
	QString filePath;
	const Command command = GetCommand(arguments, filePath);
	if (command == C_NONE){
		return false;
	}

	exitCode = 1;

	QJsonObject result;
	result[QStringLiteral("successful")] = false;

	QString errorMessage;
	if (filePath.isEmpty()){
		errorMessage = QStringLiteral("No file is given for %1").arg(command == C_EXPORT ? s_exportOption : s_importOption);
		SendErrorMessage(0, errorMessage);

		return true;
	}

	if (m_settingsFilePathCompPtr.IsValid()){
		result[QStringLiteral("settingsFilePath")] = QDir::toNativeSeparators(m_settingsFilePathCompPtr->GetPath());
	}

	bool isSuccessful = false;
	if (!CheckSettingsFile(arguments, errorMessage)){
		result[QStringLiteral("message")] = errorMessage;
	}
	else if (command == C_EXPORT){
		isSuccessful = ExportSettings(result);
	}
	else{
		QJsonObject input;
		if (ReadJsonFile(filePath, input, errorMessage)){
			const QJsonValue settings = input.value(QStringLiteral("settings"));
			if (settings.isObject()){
				isSuccessful = ImportSettings(settings.toObject(), result);
			}
			else{
				result[QStringLiteral("message")] = QStringLiteral("The file '%1' has no settings").arg(filePath);
			}
		}
		else{
			result[QStringLiteral("message")] = errorMessage;
		}
	}

	result[QStringLiteral("successful")] = isSuccessful;

	if (!isSuccessful){
		SendErrorMessage(0, result.value(QStringLiteral("message")).toString());
	}

	if (!WriteJsonFile(filePath, result, errorMessage)){
		SendErrorMessage(0, errorMessage);

		return true;
	}

	exitCode = isSuccessful ? 0 : 1;

	return true;
}


// private methods

CSettingsCommandLineHandlerComp::Command CSettingsCommandLineHandlerComp::GetCommand(const QStringList& arguments, QString& filePath)
{
	filePath.clear();

	// The first argument is the application
	for (int index = 1; index < arguments.count(); ++index){
		const QString& argument = arguments[index];

		Command command = C_NONE;
		QString option;
		if (argument == s_exportOption || argument.startsWith(s_exportOption + QLatin1Char('='))){
			command = C_EXPORT;
			option = s_exportOption;
		}
		else if (argument == s_importOption || argument.startsWith(s_importOption + QLatin1Char('='))){
			command = C_IMPORT;
			option = s_importOption;
		}
		else{
			continue;
		}

		if (argument.size() > option.size()){
			filePath = argument.mid(option.size() + 1);
		}
		else if (index + 1 < arguments.count()){
			filePath = arguments[index + 1];
		}

		return command;
	}

	return C_NONE;
}


bool CSettingsCommandLineHandlerComp::ExportSettings(QJsonObject& result) const
{
	if (!m_settingsCompPtr.IsValid() || !m_settingsRepresentationControllerCompPtr.IsValid()){
		result[QStringLiteral("message")] = QStringLiteral("The application has no settings to export");

		return false;
	}

	QJsonObject representation;
	if (!m_settingsRepresentationControllerCompPtr->GetRepresentationFromDataModel(*m_settingsCompPtr, representation)){
		result[QStringLiteral("message")] = QStringLiteral("Unable to represent the settings");

		return false;
	}

	result[QStringLiteral("settings")] = representation;

	// The GUI of the configurator is optional: the settings can be used without it
	QString qml;
	QString errorMessage;
	if (!ReadMainQml(qml, errorMessage)){
		result[QStringLiteral("message")] = errorMessage;

		return false;
	}

	if (!qml.isEmpty()){
		result[QStringLiteral("qml")] = qml;
		result[QStringLiteral("qmlPath")] = *m_qmlFilePathAttrPtr;
	}

	return true;
}


bool CSettingsCommandLineHandlerComp::ImportSettings(const QJsonObject& settings, QJsonObject& result)
{
	if (!m_settingsCompPtr.IsValid() || !m_settingsRepresentationControllerCompPtr.IsValid()){
		result[QStringLiteral("message")] = QStringLiteral("The application has no settings to import");

		return false;
	}

	// Checked first, as SetServerSettings of the server: the caller (e.g. the agent of Agentino) gets the parameter and
	// the reason of a refusal
	const IJsonRepresentationValidator* validatorPtr =
				dynamic_cast<const IJsonRepresentationValidator*>(m_settingsRepresentationControllerCompPtr.GetPtr());
	QString refusalReason;
	if ((validatorPtr != nullptr) && !validatorPtr->CheckRepresentation(settings, *m_settingsCompPtr, refusalReason)){
		result[QStringLiteral("message")] = QStringLiteral("The settings were not saved: %1").arg(refusalReason);

		return false;
	}

	// As CObserverQmlComp: the params are applied one by one, so a refused value must not leave the ones before it
	// applied (the persistence would write them)
	QJsonObject previousRepresentation;
	const bool hasPreviousRepresentation = m_settingsRepresentationControllerCompPtr->GetRepresentationFromDataModel(*m_settingsCompPtr, previousRepresentation);

	bool isApplied = false;
	{
		istd::CChangeGroup changeGroup(m_settingsCompPtr.GetPtr());

		isApplied = m_settingsRepresentationControllerCompPtr->GetDataModelFromRepresentation(settings, *m_settingsCompPtr);
		if (!isApplied){
			if (!hasPreviousRepresentation || !m_settingsRepresentationControllerCompPtr->GetDataModelFromRepresentation(previousRepresentation, *m_settingsCompPtr)){
				SendCriticalMessage(0, QStringLiteral("The settings could not be restored after a failed import"));
			}
		}
	}

	if (!isApplied){
		// The check passed: the application refused a value when it was set
		result[QStringLiteral("message")] = QStringLiteral("The settings were not saved: the application refused a value");

		return false;
	}

	// The settings as they are now: the application may correct the given values
	QJsonObject representation;
	if (m_settingsRepresentationControllerCompPtr->GetRepresentationFromDataModel(*m_settingsCompPtr, representation)){
		result[QStringLiteral("settings")] = representation;
	}

	return true;
}


bool CSettingsCommandLineHandlerComp::ReadMainQml(QString& qml, QString& errorMessage) const
{
	qml.clear();

	if (!m_qmlFilePathAttrPtr.IsValid()){
		return true;
	}

	QString qmlFilePath = *m_qmlFilePathAttrPtr;
	if (qmlFilePath.isEmpty()){
		return true;
	}

	if (qmlFilePath.startsWith(QStringLiteral("qrc:"))){
		qmlFilePath = qmlFilePath.mid(3);
	}

	QFile qmlFile(qmlFilePath);
	if (!qmlFile.open(QIODevice::ReadOnly)){
		errorMessage = QStringLiteral("Unable to read the QML of the configurator '%1': %2").arg(qmlFilePath, qmlFile.errorString());

		return false;
	}

	qml = QString::fromUtf8(qmlFile.readAll());

	return true;
}


bool CSettingsCommandLineHandlerComp::CheckSettingsFile(const QStringList& arguments, QString& errorMessage) const
{
	QString givenFilePath;
	if (!imtbase::CCommandLineTools::FindOptionValue(arguments, imtbase::CCommandLineTools::s_settingsFileOption, givenFilePath)){
		return true;
	}

	if (!m_settingsFilePathCompPtr.IsValid()){
		errorMessage = QStringLiteral("The configurator cannot work with the settings file '%1': it has no settings file that can be given on its command line")
					.arg(QDir::toNativeSeparators(givenFilePath));

		return false;
	}

	const QString settingsFilePath = QDir::cleanPath(QFileInfo(m_settingsFilePathCompPtr->GetPath()).absoluteFilePath());
	givenFilePath = QDir::cleanPath(QFileInfo(givenFilePath).absoluteFilePath());
#ifdef Q_OS_WIN
	const Qt::CaseSensitivity caseSensitivity = Qt::CaseInsensitive;
#else
	const Qt::CaseSensitivity caseSensitivity = Qt::CaseSensitive;
#endif
	if (settingsFilePath.compare(givenFilePath, caseSensitivity) != 0){
		errorMessage = QStringLiteral("The configurator cannot work with the settings file '%1': it works with '%2', its settings file cannot be given on its command line")
					.arg(QDir::toNativeSeparators(givenFilePath), QDir::toNativeSeparators(settingsFilePath));

		return false;
	}

	return true;
}


bool CSettingsCommandLineHandlerComp::ReadJsonFile(const QString& filePath, QJsonObject& content, QString& errorMessage)
{
	QFile file(filePath);
	if (!file.open(QIODevice::ReadOnly)){
		errorMessage = QStringLiteral("Unable to read '%1': %2").arg(filePath, file.errorString());

		return false;
	}

	QJsonParseError parseError;
	const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
	if (parseError.error != QJsonParseError::NoError || !document.isObject()){
		errorMessage = QStringLiteral("The file '%1' is not a JSON object: %2").arg(filePath, parseError.errorString());

		return false;
	}

	content = document.object();

	return true;
}


bool CSettingsCommandLineHandlerComp::WriteJsonFile(const QString& filePath, const QJsonObject& content, QString& errorMessage)
{
	QSaveFile file(filePath);
	if (!file.open(QIODevice::WriteOnly)){
		errorMessage = QStringLiteral("Unable to write '%1': %2").arg(filePath, file.errorString());

		return false;
	}

	file.write(QJsonDocument(content).toJson(QJsonDocument::Compact));
	if (!file.commit()){
		errorMessage = QStringLiteral("Unable to write '%1': %2").arg(filePath, file.errorString());

		return false;
	}

	return true;
}


} // namespace imtserverapp


