// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Test of the adapters of the connections in the settings described by a schema over settings given by the test:
	the connection interface of a server (imtcom::CScriptedServerConnectionInterfaceComp) and the access to the
	database (imtdb::CScriptedDatabaseAccessSettingsComp), each over a group of the schema.
*/
class CConnectionSettingsTest: public QObject
{
	Q_OBJECT

private slots:
	void testServer_ReadAndWrite();
	void testServer_ProtocolsOfTheAttributes();
	void testServer_WithoutSettings();
	void testServer_SettingsReadAtTheirFirstUse();
	void testServer_OnlyItsChangeIsNotified();
	void testServer_SecureWithExternalSsl();
	void testServer_SerializedAsServerConnectionInterfaceParam();
	void testServer_CopyFrom();
	void testDatabase_ReadAndWrite();
	void testDatabase_WithoutSettings();
	void testDatabase_SettingsReadAtTheirFirstUse();
	void testDatabase_OnlyItsChangeIsNotified();
	void testDatabase_SerializedWithoutPassword();
	void testDatabase_CopyFrom();
};


