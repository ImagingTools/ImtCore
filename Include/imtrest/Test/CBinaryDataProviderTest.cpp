// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CBinaryDataProviderTest.h"


// STL includes
#include <limits>

// Qt includes
#include <QtCore/QDir>
#include <QtCore/QDirIterator>
#include <QtCore/QFile>

// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <ifile/CRelativeFileNameParamComp.h>

// ImtCore includes
#include <imtrest/CBinaryDataProviderComp.h>


namespace
{


bool WriteFile(const QString& filePath, const QByteArray& data)
{
	QFile file(filePath);

	return QDir().mkpath(QFileInfo(filePath).absolutePath()) && file.open(QFile::WriteOnly) && file.write(data) == data.size();
}


/**
	The provider with its home directory; without a home path it is not set at all.
*/
struct CFixture
{
	icomp::TSimSharedComponentPtr<ifile::CRelativeFileNameParamComp> homePath;
	icomp::TSimSharedComponentPtr<imtrest::CBinaryDataProviderComp> provider;

	explicit CFixture(const QString& homeDirPath = QString())
	{
		if (!homeDirPath.isEmpty()){
			homePath->InitComponent();
			homePath->SetPath(homeDirPath);
			provider->SetRef("HomePath", homePath);
		}

		provider->InitComponent();
	}
};


} // namespace


// private slots

void CBinaryDataProviderTest::initTestCase()
{
	QVERIFY(m_dir.isValid());
	QVERIFY(WriteFile(m_dir.filePath("secret.txt"), "secret"));
	QVERIFY(WriteFile(m_dir.filePath("logs-old/old.log"), "secret"));
	QVERIFY(WriteFile(m_dir.filePath("logs/server.log"), "server"));
	QVERIFY(WriteFile(m_dir.filePath("logs/archive/january.log"), "january"));
}


void CBinaryDataProviderTest::FileInsideHomeIsGivenTest_data()
{
	QTest::addColumn<QByteArray>("dataId");
	QTest::addColumn<QByteArray>("expectedData");

	QTest::newRow("file") << QByteArray("server.log") << QByteArray("server");
	QTest::newRow("file in a folder") << QByteArray("archive/january.log") << QByteArray("january");
	QTest::newRow("slash at the end") << QByteArray("server.log/") << QByteArray("server");
	QTest::newRow("upper folder inside of the home") << QByteArray("archive/../server.log") << QByteArray("server");
	QTest::newRow("dots in the name") << QByteArray("archive/./january.log") << QByteArray("january");

	// A missing file is looked for in the upper folders, up to the home
	QTest::newRow("file of an upper folder") << QByteArray("archive/deep/server.log") << QByteArray("server");
	QTest::newRow("path after a file") << QByteArray("server.log/archive/january.log") << QByteArray("january");
}


void CBinaryDataProviderTest::FileInsideHomeIsGivenTest()
{
	QFETCH(QByteArray, dataId);
	QFETCH(QByteArray, expectedData);

	for (const QString& homeDirPath : {m_dir.filePath("logs"), m_dir.filePath("logs/"), m_dir.filePath("logs/archive/..")}){
		CFixture fixture(homeDirPath);

		QByteArray data;
		QVERIFY2(fixture.provider->GetData(data, dataId), qPrintable(homeDirPath));
		QCOMPARE(data, expectedData);
	}
}


void CBinaryDataProviderTest::FileOutsideHomeIsRefusedTest_data()
{
	QTest::addColumn<QByteArray>("dataId");

	QTest::newRow("upper folder") << QByteArray("../secret.txt");
	QTest::newRow("upper folder behind a folder") << QByteArray("archive/../../secret.txt");
	QTest::newRow("upper folder with backslashes") << QByteArray("..\\secret.txt");
	QTest::newRow("upper folder behind a slash") << QByteArray("/../secret.txt");
	QTest::newRow("upper folder after a file") << QByteArray("server.log/../../secret.txt");
	QTest::newRow("folder with the name of the home as its beginning") << QByteArray("../logs-old/old.log");
	QTest::newRow("absolute path") << m_dir.filePath("secret.txt").toUtf8();

	// Neither does the search of a missing file in the upper folders leave the home
	QTest::newRow("file above the home") << QByteArray("secret.txt");
	QTest::newRow("file above the home from a folder") << QByteArray("archive/secret.txt");

	QTest::newRow("home") << QByteArray();
	QTest::newRow("folder") << QByteArray("archive");
	QTest::newRow("missing file") << QByteArray("missing.log");
}


void CBinaryDataProviderTest::FileOutsideHomeIsRefusedTest()
{
	QFETCH(QByteArray, dataId);

	CFixture fixture(m_dir.filePath("logs"));

	QByteArray data;
	QVERIFY(!fixture.provider->GetData(data, dataId));
	QCOMPARE(data, QByteArray());
}


void CBinaryDataProviderTest::PartOfFileIsGivenTest()
{
	CFixture fixture(m_dir.filePath("logs"));

	QByteArray data;
	QVERIFY(fixture.provider->GetData(data, "server.log", 2, 3));
	QCOMPARE(data, QByteArray("rve"));
	QVERIFY(fixture.provider->GetData(data, "server.log", 2));
	QCOMPARE(data, QByteArray("rver"));
}


void CBinaryDataProviderTest::UnusualRangeIsHandledTest()
{
	CFixture fixture(m_dir.filePath("logs"));

	QByteArray data;
	QVERIFY(!fixture.provider->GetData(data, "server.log", -1));
	QCOMPARE(data, QByteArray());

	QVERIFY(fixture.provider->GetData(data, "server.log", 0, 0));
	QCOMPARE(data, QByteArray());

	// No buffer is allocated for more than the file has
	QVERIFY(fixture.provider->GetData(data, "server.log", 2, std::numeric_limits<qint64>::max()));
	QCOMPARE(data, QByteArray("rver"));

	QVERIFY(fixture.provider->GetData(data, "server.log", 100));
	QCOMPARE(data, QByteArray());
}


void CBinaryDataProviderTest::ProviderWithoutHomeGivesNothingTest()
{
	CFixture fixture;

	// Without a home the path would be read from the root of the file system
	QString rootedPath = m_dir.filePath("secret.txt");
	if (rootedPath.contains(':')){
		rootedPath = rootedPath.section(':', 1);
	}

	QByteArray data;
	// The root is the one of the current drive
	const QString currentPath = QDir::currentPath();
	QVERIFY(QDir::setCurrent(m_dir.path()));
	const bool isGiven = fixture.provider->GetData(data, rootedPath.toUtf8());
	QVERIFY(QDir::setCurrent(currentPath));
	QVERIFY(!isGiven);
	QCOMPARE(data, QByteArray());
}


void CBinaryDataProviderTest::ResourcesAreGivenTest()
{
	// Any resource of the program serves
	QString resourcePath;
	QDirIterator iterator(QStringLiteral(":/"), QDir::Files, QDirIterator::Subdirectories);
	while (iterator.hasNext() && resourcePath.isEmpty()){
		const QString filePath = iterator.next();
		if (iterator.fileInfo().size() > 0 && filePath.startsWith(QStringLiteral(":/")) && filePath.count('/') > 1){
			resourcePath = filePath;
		}
	}

	if (resourcePath.isEmpty()){
		QSKIP("The program has no resources");
	}

	QFile resource(resourcePath);
	QVERIFY(resource.open(QFile::ReadOnly));
	const QByteArray expectedData = resource.readAll();

	CFixture fixture(QStringLiteral(":"));

	QByteArray data;
	QVERIFY2(fixture.provider->GetData(data, resourcePath.mid(2).toUtf8()), qPrintable(resourcePath));
	QCOMPARE(data, expectedData);
}


I_ADD_TEST(CBinaryDataProviderTest);


