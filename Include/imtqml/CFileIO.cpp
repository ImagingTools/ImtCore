// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtqml/CFileIO.h>

// Qt includes
#include <QtCore/QFile>
#include <QtCore/QDebug>
#include <QtQml/QQmlEngine>


namespace imtqml
{


QByteArray FileIO::source()
{
	return m_source;
}


void FileIO::setSource(QByteArray source)
{
	m_source = source;
}


QByteArray FileIO::read()
{
	if(m_source.isEmpty()){
		return QByteArray();
	}
	QFile file(m_source);
	if(!file.exists()){
		qWarning() << "Does not exits: " << m_source;
		return QByteArray();
	}

	QByteArray data;
	if(file.open(QIODevice::ReadOnly)){
		data = file.readAll();
	}

	return data;
}


QString FileIO::readBase64()
{
	return QString::fromLatin1(read().toBase64());
}


qint64 FileIO::size()
{
	if(m_source.isEmpty()){
		return 0;
	}

	return QFile(m_source).size();
}


QByteArray FileIO::readChunk(qint64 offset, qint64 length)
{
	if(m_source.isEmpty() || offset < 0 || length <= 0){
		return QByteArray();
	}

	QFile file(m_source);
	if(!file.open(QIODevice::ReadOnly) || !file.seek(offset)){
		return QByteArray();
	}

	return file.read(length);
}


bool FileIO::write(QByteArray data)
{
	if(m_source.isEmpty()){
		return false;
	}
	QFile file(m_source);
	if(file.open(QIODevice::WriteOnly)){
		file.write(data);

		return true;
	}

	return false;
}


QString FileIO::engineBaseUrl() const
{
	QQmlEngine* enginePtr = qmlEngine(this);
	if (enginePtr == nullptr){
		return QString();
	}

	return enginePtr->baseUrl().toString();
}


} // namespace imtqml


