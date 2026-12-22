// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <ifile/CRelativeFileNameParamComp.h>


namespace imtsettings
{


/**
	Path of the settings file of an application: DefaultPath relative to ReferencePath, as RelativeFileNameParam.

	A configurator serves the services of its folder, e.g. a server and its test server with their own settings files.
	With FromCommandLine the file is given on its command line (imtbase::CCommandLineTools::s_settingsFileOption) by
	the program that runs it, e.g. Agentino. The path is taken when the component is created, before the persistence
	of the settings reads the file: changed later, the persistence would write the read settings into the other file.
*/
class CSettingsFilePathComp: public ifile::CRelativeFileNameParamComp
{
public:
	typedef ifile::CRelativeFileNameParamComp BaseClass;

	I_BEGIN_COMPONENT(CSettingsFilePathComp);
		I_ASSIGN(m_fromCommandLineAttrPtr, "FromCommandLine", "Take the settings file from the command line if it is given there: for a configurator", true, false);
	I_END_COMPONENT;

	// reimplemented (ifile::IFileNameParam)
	virtual const QString& GetPath() const override;
	virtual void SetPath(const QString& path) override;

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;

private:
	I_ATTR(bool, m_fromCommandLineAttrPtr);

	/// The absolute path given on the command line, else empty
	QString m_commandLinePath;
};


} // namespace imtsettings


