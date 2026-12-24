// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QJsonObject>

// ACF includes
#include <ifile/IFileNameParam.h>
#include <ifile/IFilePersistence.h>
#include <ilog/TLoggerCompWrap.h>
#include <iprm/IParamsSet.h>

// ImtCore includes
#include <imtbase/ICommandLineHandler.h>
#include <imtserverapp/IJsonRepresentationController.h>


namespace imtserverapp
{


/**
	Export and import of the settings of a configurator on the command line, without its GUI: other applications
	(e.g. Agentino) show the GUI of the configurator with the settings and give the changed settings back.

	The settings are represented as the GUI of the configurator gets them (Configurator.qml, CObserverQmlComp): the
	JSON of the representation controller. They are read from the settings file by the persistence of the settings of
	the application, as in the GUI. An export does not change the settings, so ifile::CAutoPersistenceComp has nothing
	to store when the application exits. An import writes the file itself, with SettingsPersistence, before it gives its
	result: the result tells whether the settings are in the file. Without SettingsPersistence or SettingsFilePath the
	persistence of the application stores them when it exits, and a failure is only logged.

	Commands (the file is UTF-8 JSON):
	- \c --settings-export=<file>	writes {"successful": true, "settings": <representation>, "qml": <main QML>,
									"qmlPath": <path of the main QML>} to the file. The main QML is the GUI of the
									configurator, read from the resources of the application.
	- \c --settings-import=<file>	applies {"settings": <representation>} of the file to the settings and writes
									{"successful": <bool>, "message": <error>, "settings": <settings after it>} to
									the same file. A refused value, or a settings file that cannot be written,
									leaves the settings unchanged.

	The exit code is 0 on success, 1 on failure; the file tells the error (if it can be written).
	The file can be given as the next argument too: \c --settings-export <file>.

	A configurator serves the services of its folder. The program that runs it gives the service with
	imtbase::CCommandLineTools::s_settingsFileOption (its settings file) and s_settingsServiceOption (its executable):
	the settings components of the configurator take them when they are created (imtsettings::CSettingsFilePathComp,
	imtsettings::CScriptedSettingsComp with FromCommandLine). The command is refused if the settings file of the
	configurator (SettingsFilePath) is not the given one: the settings of another service would be changed.
	The result gives the settings file as "settingsFilePath".
*/
class CSettingsCommandLineHandlerComp:
			public ilog::CLoggerComponentBase,
			virtual public imtbase::ICommandLineHandler
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CSettingsCommandLineHandlerComp);
		I_REGISTER_INTERFACE(imtbase::ICommandLineHandler);
		I_ASSIGN(m_settingsCompPtr, "Settings", "Settings of the application", false, "Settings");
		I_ASSIGN(m_settingsRepresentationControllerCompPtr, "SettingsRepresentationController", "Controller for representation settings", false, "SettingsRepresentationController");
		I_ASSIGN(m_qmlFilePathAttrPtr, "QmlFilePath", "Path of the main QML of the GUI of the configurator, exported with the settings (e.g. :/qml/MyApp/MyConfigurator.qml)", false, "");
		I_ASSIGN(m_settingsFilePathCompPtr, "SettingsFilePath", "Settings file read and written by the persistence of the settings: checked against the settings file given on the command line", false, "SettingsFilePath");
		I_ASSIGN(m_settingsPersistenceCompPtr, "SettingsPersistence", "Writes the settings to SettingsFilePath after an import, in the format of the persistence of the settings", false, "SettingsPersistence");
	I_END_COMPONENT;

	// reimplemented (imtbase::ICommandLineHandler)
	virtual bool HandleCommandLine(const QStringList& arguments, int& exitCode) override;

private:
	enum Command
	{
		C_NONE,
		C_EXPORT,
		C_IMPORT
	};

	static Command GetCommand(const QStringList& arguments, QString& filePath);

	bool ExportSettings(QJsonObject& result) const;
	bool ImportSettings(const QJsonObject& settings, QJsonObject& result);
	/**
		Writes the settings to the settings file, unless the persistence of the application has just written them.
	*/
	bool StoreSettings(QString& errorMessage) const;
	bool ReadMainQml(QString& qml, QString& errorMessage) const;
	/**
		Checks the settings file given on the command line, if any, against the one of the configurator.
	*/
	bool CheckSettingsFile(const QStringList& arguments, QString& errorMessage) const;

	static bool ReadJsonFile(const QString& filePath, QJsonObject& content, QString& errorMessage);
	static bool WriteJsonFile(const QString& filePath, const QJsonObject& content, QString& errorMessage);
	static bool WriteFile(const QString& filePath, const QByteArray& content, QString& errorMessage);

private:
	I_REF(iprm::IParamsSet, m_settingsCompPtr);
	I_REF(imtserverapp::IJsonRepresentationController, m_settingsRepresentationControllerCompPtr);
	I_ATTR(QString, m_qmlFilePathAttrPtr);
	I_REF(ifile::IFileNameParam, m_settingsFilePathCompPtr);
	I_REF(ifile::IFilePersistence, m_settingsPersistenceCompPtr);
};


} // namespace imtserverapp


