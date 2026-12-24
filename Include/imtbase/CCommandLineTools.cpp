// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtbase/CCommandLineTools.h>


// Qt includes
#include <QtCore/QCoreApplication>
#include <QtCore/QFile>

#if defined(Q_OS_WIN)
#include <windows.h>
#include <shellapi.h>
#ifdef _MSC_VER
#pragma comment(lib, "shell32.lib")
#endif
#elif defined(Q_OS_MACOS)
#include <crt_externs.h>
#endif


namespace imtbase
{


const QString CCommandLineTools::s_settingsFileOption = QStringLiteral("--settings-file");
const QString CCommandLineTools::s_settingsServiceOption = QStringLiteral("--settings-service");


// public static methods

QStringList CCommandLineTools::GetArguments()
{
	if (QCoreApplication::instance() != nullptr){
		return QCoreApplication::arguments();
	}

	QStringList arguments;

#if defined(Q_OS_WIN)
	int argumentCount = 0;
	LPWSTR* argumentsPtr = ::CommandLineToArgvW(::GetCommandLineW(), &argumentCount);
	if (argumentsPtr != nullptr){
		for (int index = 0; index < argumentCount; ++index){
			arguments << QString::fromWCharArray(argumentsPtr[index]);
		}

		::LocalFree(argumentsPtr);
	}
#elif defined(Q_OS_MACOS)
	const int argumentCount = *_NSGetArgc();
	char** argumentsPtr = *_NSGetArgv();
	for (int index = 0; index < argumentCount; ++index){
		arguments << QString::fromLocal8Bit(argumentsPtr[index]);
	}
#else
	QFile commandLineFile(QStringLiteral("/proc/self/cmdline"));
	if (commandLineFile.open(QIODevice::ReadOnly)){
		const QList<QByteArray> parts = commandLineFile.readAll().split('\0');

		// The command line ends with a zero
		for (int index = 0; index < parts.count(); ++index){
			if (index == parts.count() - 1 && parts[index].isEmpty()){
				break;
			}

			arguments << QString::fromLocal8Bit(parts[index]);
		}
	}
#endif

	return arguments;
}


bool CCommandLineTools::FindOptionValue(const QStringList& arguments, const QString& option, QString& value)
{
	value.clear();

	// The first argument is the executable
	for (int index = 1; index < arguments.count(); ++index){
		const QString& argument = arguments[index];
		if (argument == option){
			if (index + 1 < arguments.count()){
				value = arguments[index + 1];
			}

			return true;
		}

		if (argument.startsWith(option + QLatin1Char('='))){
			value = argument.mid(option.size() + 1);

			return true;
		}
	}

	return false;
}


} // namespace imtbase


