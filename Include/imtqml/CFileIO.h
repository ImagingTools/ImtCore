// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtCore/QByteArray>


namespace imtqml
{


class FileIO : public QObject
{
	Q_OBJECT

	Q_PROPERTY(QByteArray source READ source WRITE setSource NOTIFY sourceChanged)

public:
	QByteArray source();
	void setSource(QByteArray source);
	Q_INVOKABLE QByteArray read();
	// Qt.btoa() encodes a text and changes binary data
	Q_INVOKABLE QString readBase64();
	Q_INVOKABLE qint64 size();
	Q_INVOKABLE QByteArray readChunk(qint64 offset, qint64 length);
	Q_INVOKABLE bool write(QByteArray data);
	// Base URL of the QML engine (the server address of the GraphQL requests), as relative URLs of XMLHttpRequest are resolved against the QML file
	Q_INVOKABLE QString engineBaseUrl() const;

Q_SIGNALS:
	void sourceChanged();

private:
	QByteArray m_source;
};


} // namespace imtqml


Q_DECLARE_METATYPE(imtqml::FileIO*)


