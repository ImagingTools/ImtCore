// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtsettings/CSettingsResources.h>


// Qt includes
#include <QtCore/QDir>
#include <QtCore/QFileInfo>

// QuaZip includes
#include <quazip/quazip.h>
#include <quazip/quazipfile.h>
#include <quazip/quazipfileinfo.h>


namespace imtsettings
{


namespace
{


const QString s_archiveSuffix = QStringLiteral(".settingsResources.zip");

// The files of the archive are QML, JavaScript and JSON of some ten kilobytes
const qint64 s_maxFileSize = 4 * 1024 * 1024;


bool HasBinary(const QDir& folder, const QString& applicationName)
{
	// On Windows with ".exe", on Linux without an extension
	return QFileInfo(folder.absoluteFilePath(applicationName + QStringLiteral(".exe"))).isFile()
				|| QFileInfo(folder.absoluteFilePath(applicationName)).isFile();
}


} // namespace


const QString CSettingsResources::s_settingsConfiguratorFileName = QStringLiteral("SettingsConfigurator.qml");
const QString CSettingsResources::s_settingsViewFileName = QStringLiteral("settingsViewMain.qml");


QStringList CSettingsResources::FindArchivesInFolder(const QString& folderPath, const QString& fileName)
{
	const QDir folder(folderPath);
	const QStringList archiveNames = folder.entryList(QStringList() << QStringLiteral("*") + s_archiveSuffix, QDir::Files, QDir::Name);

	QStringList withBinary;
	QStringList withoutBinary;
	for (const QString& archiveName : archiveNames){
		const QString archivePath = folder.absoluteFilePath(archiveName);
		QByteArray data;
		QString errorMessage;
		if (ReadArchiveFile(archivePath, fileName, data, errorMessage) != RR_FOUND){
			continue;
		}

		if (HasBinary(folder, GetArchiveApplicationName(archivePath))){
			withBinary.append(archivePath);
		}
		else{
			withoutBinary.append(archivePath);
		}
	}

	return withBinary.isEmpty() ? withoutBinary : withBinary;
}


QString CSettingsResources::GetArchiveApplicationName(const QString& archivePath)
{
	QString name = QFileInfo(archivePath).fileName();
	if (name.endsWith(s_archiveSuffix, Qt::CaseInsensitive)){
		name.chop(s_archiveSuffix.size());
	}

	return name;
}


QString CSettingsResources::GetArchivePath(const QString& binaryPath)
{
	if (binaryPath.isEmpty()){
		return QString();
	}

	const QFileInfo binaryFileInfo(binaryPath);

	// Not completeBaseName(): a binary name may have dots of its own (on Linux it has no extension)
	QString binaryName = binaryFileInfo.fileName();
	if (binaryName.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive)){
		binaryName.chop(4);
	}

	return binaryFileInfo.absoluteDir().absoluteFilePath(binaryName + s_archiveSuffix);
}


QDateTime CSettingsResources::GetArchiveTime(const QString& binaryPath)
{
	const QFileInfo archiveFileInfo(GetArchivePath(binaryPath));
	if (!archiveFileInfo.isFile()){
		return QDateTime();
	}

	return archiveFileInfo.lastModified();
}


CSettingsResources::ReadResult CSettingsResources::ReadFile(
			const QString& binaryPath,
			const QString& fileName,
			QByteArray& data,
			QString& errorMessage)
{
	return ReadArchiveFile(GetArchivePath(binaryPath), fileName, data, errorMessage);
}


CSettingsResources::ReadResult CSettingsResources::ReadArchiveFile(
			const QString& archivePath,
			const QString& fileName,
			QByteArray& data,
			QString& errorMessage)
{
	data.clear();

	if (archivePath.isEmpty() || !QFileInfo(archivePath).isFile()){
		return RR_NOT_FOUND;
	}

	QuaZip zip(archivePath);
	if (!zip.open(QuaZip::mdUnzip)){
		errorMessage = QStringLiteral("Unable to open '%1' (error %2)").arg(archivePath).arg(zip.getZipError());

		return RR_ERROR;
	}

	// Only the central directory of the archive is read here
	if (!zip.setCurrentFile(fileName, QuaZip::csSensitive)){
		zip.close();

		return RR_NOT_FOUND;
	}

	QuaZipFileInfo64 entryInfo;
	if (zip.getCurrentFileInfo(&entryInfo) && entryInfo.uncompressedSize > quint64(s_maxFileSize)){
		errorMessage = QStringLiteral("The file '%1' in '%2' is too large (%3 bytes)").arg(fileName, archivePath).arg(entryInfo.uncompressedSize);
		zip.close();

		return RR_ERROR;
	}

	// Only this file of the archive is decompressed, in memory
	QuaZipFile file(&zip);
	if (!file.open(QIODevice::ReadOnly)){
		errorMessage = QStringLiteral("Unable to read the file '%1' in '%2' (error %3)").arg(fileName, archivePath).arg(file.getZipError());
		zip.close();

		return RR_ERROR;
	}

	data = file.read(s_maxFileSize + 1);
	file.close();

	// The checksum of the file is checked when it is closed (0: UNZ_OK)
	const int fileError = file.getZipError();
	zip.close();

	if (fileError != 0){
		errorMessage = QStringLiteral("The file '%1' in '%2' is damaged (error %3)").arg(fileName, archivePath).arg(fileError);
		data.clear();

		return RR_ERROR;
	}

	if (data.size() > s_maxFileSize){
		errorMessage = QStringLiteral("The file '%1' in '%2' is too large").arg(fileName, archivePath);
		data.clear();

		return RR_ERROR;
	}

	return RR_FOUND;
}


} // namespace imtsettings


