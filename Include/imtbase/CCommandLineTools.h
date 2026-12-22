// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QStringList>


namespace imtbase
{


/**
	The command line of the process, also before its QCoreApplication exists: the components of an application are
	created before it.
*/
class CCommandLineTools
{
public:
	/**
		Options of a configurator, given by the program that runs it (e.g. Agentino) to work with the settings of
		one service of the folder of the configurator:
		- \c --settings-file=<path>		the settings file of the service instead of the one of the configurator;
		- \c --settings-service=<path>	the executable of the service: its settings resources are used.
	*/
	static const QString s_settingsFileOption;
	static const QString s_settingsServiceOption;

	/**
		The arguments of the process, the first one is the executable.
	*/
	static QStringList GetArguments();

	/**
		Finds the value of an option given as \c <option>=<value> or as \c <option> \c <value>.
		\return	true if the option is given (the value can be empty)
	*/
	static bool FindOptionValue(const QStringList& arguments, const QString& option, QString& value);
};


} // namespace imtbase


