// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QDeadlineTimer>
#include <QtCore/QFileSystemWatcher>
#include <QtCore/QHash>
#include <QtCore/QJsonObject>
#include <QtCore/QRecursiveMutex>
#include <QtCore/QTimer>

// ACF includes
#include <ifile/IFileNameParam.h>
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtsettings/CSettingsScript.h>
#include <imtsettings/IScriptedSettings.h>


namespace imtsettings
{


/**
	Settings of the application described by the schema in its settings resources (<binary>.settingsResources.zip:
	settings/schema.json, settings/SettingsModel.js). The settings file is read and written by SettingsModel.js, the
	same code that its configurator and Agentino run. Without a settings file the values are taken once from the
	legacy settings file of the ACF serialization and the settings file is written.

	The files are those of the schema (file, legacyFile). An application whose ACF settings file differs from the
	schema (e.g. a test server next to the production server) gives it as LegacyFilePath: its settings file is then
	the file of the same name with the extension .json in the same folder.

	The parameters are given to other components by adapters with the usual interfaces of ACF, e.g.
	CScriptedNumericParamComp. The paths of the schema are relative to DataLocation (e.g. the company data folder).
	\ingroup Settings
*/
class CScriptedSettingsComp:
			public ilog::CLoggerComponentBase,
			virtual public IScriptedSettings
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CScriptedSettingsComp);
		I_REGISTER_INTERFACE(istd::IChangeable);
		I_REGISTER_INTERFACE(IScriptedSettings);
		I_ASSIGN(m_dataLocationCompPtr, "DataLocation", "Folder the paths of the schema are relative to, e.g. the company data folder", true, "DataLocation");
		I_ASSIGN(m_archivePathAttrPtr, "ArchivePath", "Settings resources, absolute or relative to the folder of the executable. Default: <executable name>.settingsResources.zip (see FindArchiveInFolder)", false, "");
		I_ASSIGN(m_findArchiveInFolderAttrPtr, "FindArchiveInFolder", "Without settings resources of the executable, use settings resources with a schema in its folder, preferring those whose application is there too (the first by name of several, with a warning): for a configurator of an application. Off for the application itself, which would else take those of another application of the folder", true, false);
		I_ASSIGN(m_legacyFilePathAttrPtr, "LegacyFilePath", "ACF settings file of the application, relative to DataLocation, instead of the legacyFile of the schema; the settings file is then the file of the same name with the extension .json. Empty: the files of the schema", false, "");
		I_ASSIGN(m_autoReloadAttrPtr, "AutoReload", "Read the settings file again when another program changes it", true, true);
		I_ASSIGN(m_fromCommandLineAttrPtr, "FromCommandLine", "Take the ACF settings file (as LegacyFilePath) and the settings resources (of the executable of the service) from the command line if they are given there (see imtbase::CCommandLineTools): for a configurator", true, false);
	I_END_COMPONENT;

	// reimplemented (imtsettings::IScriptedSettings)
	virtual QJsonValue GetValue(const QByteArray& path) const override;
	virtual bool SetValue(const QByteArray& path, const QJsonValue& value, QString* errorMessagePtr = nullptr) override;
	virtual QJsonObject GetParameterInfo(const QByteArray& path) const override;
	virtual QString GetDataLocation() const override;

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

private:
	enum LoadState
	{
		LS_NONE,
		LS_LOADED,
		LS_FAILED
	};

	/**
		Reads the settings resources and the settings file at the first use: the components of an application are
		created before its QCoreApplication, and QJSEngine needs one. Without it nothing is read yet.
		The caller holds m_mutex.
	*/
	bool EnsureLoaded() const;
	void Load();
	QString FindArchive(QString& warningMessage) const;
	bool LoadScripts(QString& errorMessage);
	QString GetAbsolutePath(const QString& relativePath) const;
	/**
		The value of an option of the command line if FromCommandLine is on and the option is given, else empty.
	*/
	QString GetCommandLineValue(const QString& option) const;
	/**
		Reads the settings file if it is not the one known (m_fileContent).
		\return	true if the values are those of the settings file now, false if it could not be read.
	*/
	bool ReadSettingsFile(bool isInitial);
	/**
		The settings file could not be read: it is read again a moment later, it may be being written by another
		program (e.g. Agentino or an editor that writes it in place). The error is reported when no attempt is left.
	*/
	void RetryReadSettingsFile(const QString& errorMessage);
	bool WriteSettingsFile(const QByteArray& content, QString& errorMessage);
	void WatchSettingsFile();
	/**
		Watches the settings file and its folder if they exist and are not watched yet: the folder may be created with
		the first settings file, a replaced file is not watched any more. In the thread of the application.
		\return	true if the folder was not watched until now.
	*/
	bool WatchPaths();

	static QJsonValue GetValueAt(const QJsonObject& values, const QByteArray& path);

private:
	I_REF(ifile::IFileNameParam, m_dataLocationCompPtr);
	I_ATTR(QString, m_archivePathAttrPtr);
	I_ATTR(bool, m_findArchiveInFolderAttrPtr);
	I_ATTR(QString, m_legacyFilePathAttrPtr);
	I_ATTR(bool, m_autoReloadAttrPtr);
	I_ATTR(bool, m_fromCommandLineAttrPtr);

	/// Recursive: the observers notified in the changing thread read the values
	mutable QRecursiveMutex m_mutex;
	LoadState m_loadState = LS_NONE;
	CSettingsScript m_script;
	/// Descriptions of the parameters: the schema is part of the application
	mutable QHash<QByteArray, QJsonObject> m_parameterInfos;
	QString m_filePath;
	QString m_legacyFilePath;
	QJsonObject m_values;
	/// Content of the settings file as last read or written: a change notified by the watcher is ours if equal
	QByteArray m_fileContent;
	/// The settings file was not read yet: the first read that succeeds takes the settings as at the start
	bool m_isFirstReadPending = true;
	/// The settings file could not be read and is read again until m_readRetryDeadline
	bool m_isReadRetrying = false;
	QDeadlineTimer m_readRetryDeadline;
	std::unique_ptr<QFileSystemWatcher> m_watcherPtr;
	/// Reads the settings file again after it could not be read; in the thread of the application, as the watcher
	std::unique_ptr<QTimer> m_readRetryTimerPtr;
	/// Reads the settings file when its folder has not changed for a moment; in the thread of the application
	std::unique_ptr<QTimer> m_changeReadTimerPtr;
	/// The settings file is read at the latest then, even if its folder keeps changing; used in the thread of the application
	QDeadlineTimer m_changeReadDeadline;
};


} // namespace imtsettings


