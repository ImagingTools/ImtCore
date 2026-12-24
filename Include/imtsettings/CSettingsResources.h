// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QDateTime>
#include <QtCore/QString>
#include <QtCore/QStringList>


namespace imtsettings
{


/**
	Settings resources of an application: the zip archive <binary name>.settingsResources.zip next to its binary
	(the binary name without ".exe", e.g. PumaServerPg.settingsResources.zip), created at build time
	(Config/CMake/SettingsResources.cmake). The files are read from the archive without unpacking it:
	- SettingsConfigurator.qml - the access of Agentino to the settings file of a service;
	- settingsViewMain.qml - the main QML of the GUI of the settings, optional;
	- settings/schema.json and settings/SettingsModel.js - the settings described by a schema, optional
	  (see CSettingsScript).
	The binary itself is not read: it may be packed or encrypted.
*/
class CSettingsResources
{
public:
	enum ReadResult
	{
		RR_FOUND,
		RR_NOT_FOUND,	///< no archive or no such file in it
		RR_ERROR
	};

	static const QString s_settingsConfiguratorFileName;
	static const QString s_settingsViewFileName;

	/**
		Path of the archive of the binary (whether it exists or not).
	*/
	static QString GetArchivePath(const QString& binaryPath);

	/**
		Modification time of the archive of the binary, invalid if it does not exist.
	*/
	static QDateTime GetArchiveTime(const QString& binaryPath);

	/**
		Reads a file of the archive of the binary into \a data.
	*/
	static ReadResult ReadFile(const QString& binaryPath, const QString& fileName, QByteArray& data, QString& errorMessage);

	/**
		Reads a file of the archive into \a data.
	*/
	static ReadResult ReadArchiveFile(const QString& archivePath, const QString& fileName, QByteArray& data, QString& errorMessage);

	/**
		Archives of the folder holding \a fileName, sorted by name: those whose binary is in the folder too or, if
		there are none, all of them. So a configurator takes the archive of its application: an archive of another
		application, e.g. one of the build folder in a package of one application, has no binary there.
	*/
	static QStringList FindArchivesInFolder(const QString& folderPath, const QString& fileName);

	/**
		Name of the application of the archive: the binary name without ".exe".
	*/
	static QString GetArchiveApplicationName(const QString& archivePath);
};


} // namespace imtsettings


