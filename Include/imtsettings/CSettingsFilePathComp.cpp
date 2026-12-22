// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtsettings/CSettingsFilePathComp.h>


// Qt includes
#include <QtCore/QDir>
#include <QtCore/QFileInfo>

// ACF includes
#include <istd/CChangeNotifier.h>

// ImtCore includes
#include <imtbase/CCommandLineTools.h>


namespace imtsettings
{


// reimplemented (ifile::IFileNameParam)

const QString& CSettingsFilePathComp::GetPath() const
{
	if (!m_commandLinePath.isEmpty()){
		return m_commandLinePath;
	}

	return BaseClass::GetPath();
}


void CSettingsFilePathComp::SetPath(const QString& path)
{
	if (!m_commandLinePath.isEmpty()){
		if (path.isEmpty()){
			return;
		}

		const QString absolutePath = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
		if (absolutePath != m_commandLinePath){
			istd::CChangeNotifier notifier(this);

			m_commandLinePath = absolutePath;
		}

		return;
	}

	BaseClass::SetPath(path);
}


// protected methods

// reimplemented (icomp::CComponentBase)

void CSettingsFilePathComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	if (!*m_fromCommandLineAttrPtr){
		return;
	}

	QString filePath;
	if (imtbase::CCommandLineTools::FindOptionValue(imtbase::CCommandLineTools::GetArguments(), imtbase::CCommandLineTools::s_settingsFileOption, filePath)
				&& !filePath.isEmpty()){
		m_commandLinePath = QDir::cleanPath(QFileInfo(filePath).absoluteFilePath());
	}
}


} // namespace imtsettings


