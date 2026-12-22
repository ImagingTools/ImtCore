// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QFileSystemWatcher>
#include <QtCore/QHash>
#include <QtCore/QJsonObject>
#include <QtCore/QRecursiveMutex>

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
		I_ASSIGN(m_findArchiveInFolderAttrPtr, "FindArchiveInFolder", "Without settings resources of the executable, use the first settings resources with a schema in its folder: for a configurator of an application. Off for the application itself, which would else take those of another application of the folder", true, false);
		I_ASSIGN(m_legacyFilePathAttrPtr, "LegacyFilePath", "ACF settings file of the application, relative to DataLocation, instead of the legacyFile of the schema; the settings file is then the file of the same name with the extension .json. Empty: the files of the schema", false, "");
		I_ASSIGN(m_autoReloadAttrPtr, "AutoReload", "Read the settings file again when another program changes it", true, true);
	I_END_COMPONENT;

	// reimplemented (imtsettings::IScriptedSettings)
	virtual QJsonValue GetValue(const QByteArray& path) const override;
	virtual bool SetValue(const QByteArray& path, const QJsonValue& value, QString* errorMessagePtr = nullptr) override;
	virtual QJsonObject GetParameterInfo(const QByteArray& path) const override;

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
	QString FindArchive() const;
	bool LoadScripts(QString& errorMessage);
	QString GetAbsolutePath(const QString& relativePath) const;
	void ReadSettingsFile(bool isInitial);
	bool WriteSettingsFile(const QByteArray& content, QString& errorMessage);
	void WatchSettingsFile();

	static QJsonValue GetValueAt(const QJsonObject& values, const QByteArray& path);

private:
	I_REF(ifile::IFileNameParam, m_dataLocationCompPtr);
	I_ATTR(QString, m_archivePathAttrPtr);
	I_ATTR(bool, m_findArchiveInFolderAttrPtr);
	I_ATTR(QString, m_legacyFilePathAttrPtr);
	I_ATTR(bool, m_autoReloadAttrPtr);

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
	std::unique_ptr<QFileSystemWatcher> m_watcherPtr;
};


} // namespace imtsettings


