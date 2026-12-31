// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtCore/QTemporaryDir>
#include <QtQml/QQmlEngine>

// ImtCore includes
#include "CGqlTestTransport.h"
#include "CWindowInspector.h"


namespace imtqmltest
{


/**
	Qt Quick Test setup: makes the ImtCore QML modules importable from their resources
	and routes the network traffic of every test engine to CGqlTestTransport (QML singleton \c GqlTestTransport of the module \c imtqmltest).
*/
class CQmlTestSetup: public QObject
{
	Q_OBJECT

public:
	CQmlTestSetup();

public Q_SLOTS:
	void applicationAvailable();
	void qmlEngineAvailable(QQmlEngine* enginePtr);

private:
	// QML Settings of the run, empty at its start
	QTemporaryDir m_settingsDir;
	CGqlTestTransport m_transport;
	CWindowInspector m_windowInspector;
	CGqlTestNetworkAccessManagerFactory m_networkAccessManagerFactory;
};


} // namespace imtqmltest


