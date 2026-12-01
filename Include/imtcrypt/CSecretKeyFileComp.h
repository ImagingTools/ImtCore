// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QMutex>

// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <ifile/IFileNameParam.h>

// ImtCore includes
#include <imtcrypt/ISecretKeyProvider.h>


namespace imtcrypt
{


/**
	Key of the server kept in a file beside the data of the server.
	The file is created with a random key on first use, readable and writable by the owner only (on Windows the
	folder ACL applies). It must be part of the backup: without it the encrypted secrets cannot be read. It must not
	be stored in the database, so a copy of the database alone does not reveal the secrets.

	\ingroup Cryptography
*/
class CSecretKeyFileComp:
			public ilog::CLoggerComponentBase,
			virtual public ISecretKeyProvider
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CSecretKeyFileComp);
		I_REGISTER_INTERFACE(ISecretKeyProvider);
		I_ASSIGN(m_filePathAttrPtr, "FilePath", "Path of the key file; FileNameParam takes precedence", false, "");
		I_ASSIGN(m_fileNameParamCompPtr, "FileNameParam", "Path of the key file, a setting of the server", false, "FileNameParam");
	I_END_COMPONENT;

	CSecretKeyFileComp();

	// reimplemented (ISecretKeyProvider)
	virtual QByteArray GetSecretKey() const override;

	/**
		Read the key from a file, or create the file with a new key if it does not exist.
		The creation is locked with the file <path>.lock, so processes sharing the file create a single key.
		\return Empty if the file has another size or cannot be read or written.
	*/
	static QByteArray LoadOrCreateKey(const QString& filePath, QString& errorMessage);

private:
	QString GetFilePath() const;

	I_ATTR(QString, m_filePathAttrPtr);
	I_REF(ifile::IFileNameParam, m_fileNameParamCompPtr);

	mutable QMutex m_mutex;
	mutable QByteArray m_key;
	mutable QString m_keyFilePath;
};


} // namespace imtcrypt


