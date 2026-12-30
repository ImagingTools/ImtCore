// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <itest/CStandardTestExecutor.h>


// Qt includes
#include <QtGui/QGuiApplication>


int main(int argc, char** argv)
{
	// The test needs no window; an explicit QT_QPA_PLATFORM still wins
	if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")){
		qputenv("QT_QPA_PLATFORM", "offscreen");
	}

	QGuiApplication app(argc, argv);
	itest::CStandardTestExecutor instance;

	return instance.RunTests(argc, argv);
}

