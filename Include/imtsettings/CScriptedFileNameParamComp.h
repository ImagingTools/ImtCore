// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QMutex>
#include <QtCore/QString>

// ACF includes
#include <ifile/IFileNameParam.h>

// ImtCore includes
#include <imtsettings/CScriptedParamCompBase.h>


namespace imtsettings
{


/**
	A parameter of the type path of the settings described by a schema (IScriptedSettings), as an
	ifile::IFileNameParam: a replacement of ifile::CRelativeFileNameParamComp (FilePck/RelativeFileNameParam) for the
	components using the path and for the representation controllers of the GUI of the settings (FileNameParam).

	The path is always absolute here. The settings file of the schema keeps a path in the folder of the settings
	(IScriptedSettings::GetDataLocation()) relative to it, any other path absolute. The path type is the "pathType"
	of the schema.

	For a settings file of the ACF serialization holding the parameter it is stored under the "Path" tag, as by
	ifile::CFileNameParam, and always absolute: an older version of the application reads it with its
	RelativeFileNameParam, which keeps an absolute path. A value read from such a file is ignored.
	\ingroup Settings
*/
class CScriptedFileNameParamComp:
			public CScriptedParamCompBase,
			virtual public ifile::IFileNameParam
{
public:
	typedef CScriptedParamCompBase BaseClass;

	I_BEGIN_COMPONENT(CScriptedFileNameParamComp);
		I_REGISTER_INTERFACE(ifile::IFileNameParam);
		I_REGISTER_INTERFACE(iser::ISerializable);
		I_REGISTER_INTERFACE(istd::IChangeable);
		I_ASSIGN(m_defaultPathAttrPtr, "DefaultPath", "Path when the settings are not available; a relative path is relative to ReferencePath", true, "");
		I_ASSIGN(m_pathTypeAttrPtr, "PathType", "Path type when the settings are not available: 1 - file, 2 - directory (ifile::IFileNameParam::PathType)", true, ifile::IFileNameParam::PT_FILE);
		I_ASSIGN(m_referencePathCompPtr, "ReferencePath", "Folder DefaultPath is relative to, e.g. the company data folder", false, "ReferencePath");
	I_END_COMPONENT;

	// reimplemented (ifile::IFileNameParam)
	virtual int GetPathType() const override;
	virtual const QString& GetPath() const override;
	virtual void SetPath(const QString& path) override;

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;

	// reimplemented (istd::IChangeable)
	virtual bool CopyFrom(const istd::IChangeable& object, CompatibilityMode mode = CM_WITHOUT_REFS) override;

protected:
	/**
		Set the path in the settings.
		\return False if the path is refused by the schema or the settings are not available.
	*/
	bool SetSettingsPath(const QString& path);

	/// The absolute path of the settings, else DefaultPath
	QString CalculatePath() const;

	/// The path in the folder, if it is relative
	static QString GetAbsolutePath(const QString& path, const QString& folder);

	/// Whether the paths name the same file; on Windows ignoring the case
	static bool IsSamePath(const QString& first, const QString& second);

private:
	I_ATTR(QString, m_defaultPathAttrPtr);
	I_ATTR(int, m_pathTypeAttrPtr);
	I_REF(ifile::IFileNameParam, m_referencePathCompPtr);

	/// The last path given by GetPath(): it returns a reference
	mutable QString m_path;
	mutable QMutex m_pathMutex;
};


} // namespace imtsettings


