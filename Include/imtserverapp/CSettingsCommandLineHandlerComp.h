// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QJsonObject>

// ACF includes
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
	JSON of the representation controller. They are read from and written to the settings file by the persistence of
	the settings of the application, as in the GUI.

	Commands (the file is UTF-8 JSON):
	- \c --settings-export=<file>	writes {"successful": true, "settings": <representation>, "qml": <main QML>,
									"qmlPath": <path of the main QML>} to the file. The main QML is the GUI of the
									configurator, read from the resources of the application.
	- \c --settings-import=<file>	applies {"settings": <representation>} of the file to the settings and writes
									{"successful": <bool>, "message": <error>, "settings": <settings after it>} to
									the same file. A refused value leaves the settings unchanged.

	The exit code is 0 on success, 1 on failure; the file tells the error (if it can be written).
	The file can be given as the next argument too: \c --settings-export <file>.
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
	bool ReadMainQml(QString& qml, QString& errorMessage) const;

	static bool ReadJsonFile(const QString& filePath, QJsonObject& content, QString& errorMessage);
	static bool WriteJsonFile(const QString& filePath, const QJsonObject& content, QString& errorMessage);

private:
	I_REF(iprm::IParamsSet, m_settingsCompPtr);
	I_REF(imtserverapp::IJsonRepresentationController, m_settingsRepresentationControllerCompPtr);
	I_ATTR(QString, m_qmlFilePathAttrPtr);
};


} // namespace imtserverapp


