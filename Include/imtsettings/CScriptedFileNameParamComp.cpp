// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtsettings/CScriptedFileNameParamComp.h>


// Qt includes
#include <QtCore/QDir>
#include <QtCore/QMutexLocker>

// ACF includes
#include <iser/CArchiveTag.h>
#include <iser/IArchive.h>


namespace imtsettings
{


// public methods

// reimplemented (ifile::IFileNameParam)

int CScriptedFileNameParamComp::GetPathType() const
{
	const QJsonObject info = GetSettingsParameterInfo();
	if (info.isEmpty()){
		return *m_pathTypeAttrPtr;
	}

	return (info.value(QStringLiteral("pathType")).toString() == QStringLiteral("directory")) ? PT_DIRECTORY : PT_FILE;
}


const QString& CScriptedFileNameParamComp::GetPath() const
{
	const QString path = CalculatePath();

	QMutexLocker locker(&m_pathMutex);

	// Assigned only when it changes: a reference given before stays valid as long as the path is the same
	if (path != m_path){
		m_path = path;
	}

	return m_path;
}


void CScriptedFileNameParamComp::SetPath(const QString& path)
{
	SetSettingsPath(path);
}


// reimplemented (iser::ISerializable)

bool CScriptedFileNameParamComp::Serialize(iser::IArchive& archive)
{
	// The tag of ifile::CFileNameParam
	static iser::CArchiveTag pathTag("Path", "File path", iser::CArchiveTag::TT_LEAF);

	QString path;
	if (archive.IsStoring()){
		path = GetPath();
	}

	bool retVal = archive.BeginTag(pathTag);
	retVal = retVal && archive.Process(path);
	retVal = retVal && archive.EndTag(pathTag);

	return retVal;
}


// reimplemented (istd::IChangeable)

bool CScriptedFileNameParamComp::CopyFrom(const istd::IChangeable& object, CompatibilityMode /*mode*/)
{
	const ifile::IFileNameParam* fileNameParamPtr = dynamic_cast<const ifile::IFileNameParam*>(&object);
	if (fileNameParamPtr == nullptr){
		return false;
	}

	return SetSettingsPath(fileNameParamPtr->GetPath());
}


// protected methods

bool CScriptedFileNameParamComp::SetSettingsPath(const QString& path)
{
	// A relative path is relative to the folder of the settings, as the schema takes it
	const QString absolutePath = GetAbsolutePath(path, GetSettingsDataLocation());
	if (!absolutePath.isEmpty() && IsSamePath(absolutePath, CalculatePath())){
		return true;
	}

	return SetSettingsValue(QJsonValue(QDir::fromNativeSeparators(path)));
}


QString CScriptedFileNameParamComp::CalculatePath() const
{
	const QJsonValue value = GetSettingsValue();
	if (value.isString()){
		return GetAbsolutePath(value.toString(), GetSettingsDataLocation());
	}

	const QString referencePath = m_referencePathCompPtr.IsValid() ? m_referencePathCompPtr->GetPath() : QString();

	return GetAbsolutePath(*m_defaultPathAttrPtr, referencePath);
}


QString CScriptedFileNameParamComp::GetAbsolutePath(const QString& path, const QString& folder)
{
	if (path.isEmpty()){
		return QString();
	}

	const QString normalizedPath = QDir::fromNativeSeparators(path);
	if (QDir::isAbsolutePath(normalizedPath) || folder.isEmpty()){
		return QDir::cleanPath(normalizedPath);
	}

	return QDir::cleanPath(QDir(folder).absoluteFilePath(normalizedPath));
}


bool CScriptedFileNameParamComp::IsSamePath(const QString& first, const QString& second)
{
#ifdef Q_OS_WIN
	const Qt::CaseSensitivity caseSensitivity = Qt::CaseInsensitive;
#else
	const Qt::CaseSensitivity caseSensitivity = Qt::CaseSensitive;
#endif

	return QDir::cleanPath(QDir::fromNativeSeparators(first)).compare(QDir::cleanPath(QDir::fromNativeSeparators(second)), caseSensitivity) == 0;
}


} // namespace imtsettings


