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
		\param isStoreNeeded	true if the command changed data that the components still have to store: the
								application gives them the shutdown status then, as at its usual exit. A command that
								only reads, or that stored its changes itself, gives false: the persistence would
								write its objects as they were read at the start, over a change another program made
								to the file since.
		\return	true if the command line was handled: the application exits with \a exitCode.
	*/
	virtual bool HandleCommandLine(const QStringList& arguments, int& exitCode, bool& isStoreNeeded) = 0;
};


} // namespace imtbase


