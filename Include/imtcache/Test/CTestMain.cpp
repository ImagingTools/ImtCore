// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <itest/CStandardTestExecutor.h>

// Qt includes
#include <QtCore/QCoreApplication>


// The SQL scripts of the cache tables are resources of the static library
static void InitResources()
{
	Q_INIT_RESOURCE(imtcache);
}

static const bool s_isResourcesInitialized = (InitResources(), true);


int main(int argc, char* argv[])
{
	QCoreApplication app(argc, argv);
	itest::CStandardTestExecutor instance;

	return instance.RunTests(argc, argv);
}

