// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QStringList>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtbase
{


/**
	Handles the command line of an application before the application starts its usual work (e.g. creates its GUI):
	a command given on the command line is executed instead, then the application exits.
*/
class ICommandLineHandler: virtual public istd::IPolymorphic
{
public:
	/**
		Executes the command of the command line, if it has one of the commands of the handler.
		\param arguments	arguments of the application (QCoreApplication::arguments()).
		\param exitCode		exit code of the application, if the command line was handled.
		\return	true if the command line was handled: the application exits with \a exitCode.
	*/
	virtual bool HandleCommandLine(const QStringList& arguments, int& exitCode) = 0;
};


} // namespace imtbase


