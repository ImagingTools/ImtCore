// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtCore/QThreadPool>
#include <QtCore/QUrl>

// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtcrypt/ISecretStoreMaintenance.h>


namespace imtserverapp
{


/**
	Maintenance of a secret store for the QML of a configurator: its state, recovery files of the master key and the
	rotation of the key. Registered as QML singleton SecretStoreController in com.imtcore.imtserverapp 1.0 when the
	component is created, so it must be created before the QML (ComponentsToPreInitialize of the application).

	Export, import and rotation run in the background (the key of a recovery file is derived with scrypt), one at a
	time; operationFinished reports the result.
*/
class CSecretStoreQmlControllerComp: public QObject, public ilog::CLoggerComponentBase
{
	Q_OBJECT
	Q_PROPERTY(bool busy READ IsBusy NOTIFY busyChanged)
	Q_PROPERTY(bool isReadable READ IsReadable NOTIFY statusChanged)
	Q_PROPERTY(int secretCount READ GetSecretCount NOTIFY statusChanged)
	Q_PROPERTY(bool isKeyAvailable READ IsKeyAvailable NOTIFY statusChanged)
	Q_PROPERTY(bool isKeyMissing READ IsKeyMissing NOTIFY statusChanged)
	Q_PROPERTY(QString keyId READ GetKeyId NOTIFY statusChanged)
	Q_PROPERTY(QString foreignKeyIds READ GetForeignKeyIds NOTIFY statusChanged)
	Q_PROPERTY(QString keyProtection READ GetKeyProtection NOTIFY statusChanged)
	Q_PROPERTY(QString problem READ GetProblem NOTIFY statusChanged)

public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CSecretStoreQmlControllerComp);
		I_ASSIGN(m_secretStoreCompPtr, "SecretStore", "Secret store to maintain", true, "SecretStore");
	I_END_COMPONENT;

	bool IsBusy() const;
	bool IsReadable() const;
	int GetSecretCount() const;
	bool IsKeyAvailable() const;
	bool IsKeyMissing() const;
	QString GetKeyId() const;
	/// IDs of other master keys some secrets were encrypted with, separated by commas
	QString GetForeignKeyIds() const;
	QString GetKeyProtection() const;
	/// First problem of the store; empty if it is usable
	QString GetProblem() const;

	/// Read the state of the store again
	Q_INVOKABLE void refresh();

	/**
		Write a recovery file of the master key (a local file URL, e.g. of a file dialog), encrypted under \c passphrase,
		readable by the owner only.
		\return \c false if an operation is running.
	*/
	Q_INVOKABLE bool exportRecovery(const QUrl& fileUrl, const QString& passphrase);

	/**
		Restore the master key from a recovery file, e.g. on a new machine.
		\return \c false if an operation is running.
	*/
	Q_INVOKABLE bool importRecovery(const QUrl& fileUrl, const QString& passphrase);

	/**
		Replace the master key by a new one; recovery files of the old key are of no use afterwards.
		\return \c false if an operation is running.
	*/
	Q_INVOKABLE bool rotateMasterKey();

Q_SIGNALS:
	void busyChanged();
	void statusChanged();
	/// \c operation is Export, Import or Rotate; \c message says what happened or why it failed
	void operationFinished(const QString& operation, bool succeeded, const QString& message);

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

private:
	struct OperationResult
	{
		bool succeeded = false;
		QString message;
	};

	/// The passphrase is wiped
	OperationResult ExportRecovery(const QString& filePath, QByteArray& passphrase) const;
	/// The passphrase is wiped
	OperationResult ImportRecovery(const QString& filePath, QByteArray& passphrase) const;
	OperationResult RotateMasterKey() const;
	/// Runs \c operation in the background and reports its result in the thread of this object
	template<class Operation>
	bool StartOperation(const QString& operationId, Operation&& operation);
	void OnOperationFinished(const QString& operationId, const OperationResult& result);

private:
	I_REF(imtcrypt::ISecretStoreMaintenance, m_secretStoreCompPtr);

	imtcrypt::ISecretStoreMaintenance::Status m_status;
	bool m_isBusy = false;
	QThreadPool m_threadPool;
};


} // namespace imtserverapp


