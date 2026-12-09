// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QTemporaryDir>
#include <QtCore/QVariantMap>

// ACF includes
#include <icomp/CRegistryElement.h>

// ImtCore includes
#include <imtbase/IObjectCollection.h>
#include <imtdb/IDatabaseConnectionConfigurator.h>
#include <imtdb/IDatabaseEngine.h>
#include <GeneratedFiles/imtdbTest/CDatabaseEnginesTest.h>


/**
	The composition of the tests (Partitura/DatabaseEnginesTest.acc) in a temporary directory. The settings (the paths of the databases
	and the values that the caller gives) are set before the components are got, the attributes that are not given have the defaults
	of the components. The connections of the engines are closed before the directory is removed.
*/
class CEngines
{
public:
	explicit CEngines(const QVariantMap& settings = QVariantMap());
	~CEngines();

	bool IsValid() const;

	/**
		The engine with the configurator of the connections.
	*/
	imtdb::IDatabaseEngine* GetConfiguredEngine();

	/**
		The common engine without the configurator.
	*/
	imtdb::IDatabaseEngine* GetCommonEngine();

	/**
		The engine whose database is in the memory: the WAL mode of the configurator cannot be set there, so the connection is not set up.
	*/
	imtdb::IDatabaseEngine* GetFailingEngine();

	imtdb::IDatabaseConnectionConfigurator* GetConfigurator();

	/**
		The document collection on the database of the common engine, its table is "Documents".
	*/
	imtbase::IObjectCollection* GetDocuments();

	/**
		The path of the database file of the configured engine, the test can open a connection to it itself.
	*/
	QString GetConfiguredDatabasePath() const;

private:
	template <class Value>
	static void SetSetting(icomp::CRegistryElement& element, const QByteArray& attributeId, const Value& value);
	static void SetSetting(icomp::CRegistryElement& element, const QByteArray& attributeId, const QVariant& value);

private:
	QTemporaryDir m_dir;
	icomp::CRegistryElement m_settingsElement;
	std::unique_ptr<CDatabaseEnginesTest> m_compositionPtr;
};

