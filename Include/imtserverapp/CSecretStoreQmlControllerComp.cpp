// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtserverapp/CSecretStoreQmlControllerComp.h>


// Qt includes
#include <QtCore/QFile>
#include <QtCore/QSaveFile>
#include <QtQml/QQmlEngine>


namespace imtserverapp
{


namespace
{


/// A recovery file is a small JSON document; a larger file is no recovery file
const qint64 s_maxRecoveryFileSize = 64 * 1024;


void Wipe(QByteArray& data)
{
	volatile char* dataPtr = data.data();
	for (qsizetype index = 0; index < data.size(); ++index){
		dataPtr[index] = 0;
	}

	data.clear();
}


} // anonymous namespace


// public methods

bool CSecretStoreQmlControllerComp::IsBusy() const
{
	return m_isBusy;
}


bool CSecretStoreQmlControllerComp::IsReadable() const
{
	return m_status.isReadable;
}


int CSecretStoreQmlControllerComp::GetSecretCount() const
{
	return m_status.secretCount;
}


bool CSecretStoreQmlControllerComp::IsKeyAvailable() const
{
	return m_status.isKeyAvailable;
}


bool CSecretStoreQmlControllerComp::IsKeyMissing() const
{
	return m_status.isKeyMissing;
}


QString CSecretStoreQmlControllerComp::GetKeyId() const
{
	return QString::fromLatin1(m_status.keyId);
}


QString CSecretStoreQmlControllerComp::GetForeignKeyIds() const
{
	return QString::fromLatin1(m_status.foreignKeyIds.join(", "));
}


QString CSecretStoreQmlControllerComp::GetKeyProtection() const
{
	return m_status.keyProtection;
}


QString CSecretStoreQmlControllerComp::GetProblem() const
{
	return m_status.problem;
}


void CSecretStoreQmlControllerComp::refresh()
{
	if (m_isBusy){
		return;
	}

	m_status = m_secretStoreCompPtr->GetStatus();

	Q_EMIT statusChanged();
}


bool CSecretStoreQmlControllerComp::exportRecovery(const QUrl& fileUrl, const QString& passphrase)
{
	return StartOperation(QStringLiteral("Export"), [this, filePath = fileUrl.toLocalFile(), passphraseData = passphrase.toUtf8()]() mutable {
		return ExportRecovery(filePath, passphraseData);
	});
}


bool CSecretStoreQmlControllerComp::importRecovery(const QUrl& fileUrl, const QString& passphrase)
{
	return StartOperation(QStringLiteral("Import"), [this, filePath = fileUrl.toLocalFile(), passphraseData = passphrase.toUtf8()]() mutable {
		return ImportRecovery(filePath, passphraseData);
	});
}


bool CSecretStoreQmlControllerComp::rotateMasterKey()
{
	return StartOperation(QStringLiteral("Rotate"), [this](){
		return RotateMasterKey();
	});
}


// protected methods

// reimplemented (icomp::CComponentBase)

void CSecretStoreQmlControllerComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	m_threadPool.setMaxThreadCount(1);

	m_status = m_secretStoreCompPtr->GetStatus();

	qmlRegisterSingletonInstance<CSecretStoreQmlControllerComp>("com.imtcore.imtserverapp", 1, 0, "SecretStoreController", this);
}


void CSecretStoreQmlControllerComp::OnComponentDestroyed()
{
	// a running operation uses the store
	m_threadPool.waitForDone();

	BaseClass::OnComponentDestroyed();
}


// private methods

CSecretStoreQmlControllerComp::OperationResult CSecretStoreQmlControllerComp::ExportRecovery(const QString& filePath, QByteArray& passphrase) const
{
	OperationResult retVal;

	QByteArray document;
	QString errorMessage;
	const bool isExported = m_secretStoreCompPtr->ExportRecovery(passphrase, document, errorMessage);
	Wipe(passphrase);
	if (!isExported){
		retVal.message = errorMessage;

		return retVal;
	}

	QSaveFile file(filePath);
	if (!file.open(QIODevice::WriteOnly)){
		retVal.message = QStringLiteral("Unable to write the recovery file");

		return retVal;
	}

	file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
	if (file.write(document) != document.size() || !file.commit()){
		retVal.message = QStringLiteral("Unable to write the recovery file");

		return retVal;
	}

	retVal.succeeded = true;

	return retVal;
}


CSecretStoreQmlControllerComp::OperationResult CSecretStoreQmlControllerComp::ImportRecovery(const QString& filePath, QByteArray& passphrase) const
{
	OperationResult retVal;

	QFile file(filePath);
	if (!file.open(QIODevice::ReadOnly)){
		Wipe(passphrase);
		retVal.message = QStringLiteral("Unable to read the recovery file");

		return retVal;
	}

	const QByteArray document = file.read(s_maxRecoveryFileSize);
	file.close();

	QString errorMessage;
	retVal.succeeded = m_secretStoreCompPtr->ImportRecovery(document, passphrase, errorMessage);
	Wipe(passphrase);
	retVal.message = errorMessage;

	return retVal;
}


CSecretStoreQmlControllerComp::OperationResult CSecretStoreQmlControllerComp::RotateMasterKey() const
{
	OperationResult retVal;

	QByteArray newKeyId;
	QString errorMessage;
	retVal.succeeded = m_secretStoreCompPtr->RotateMasterKey(newKeyId, errorMessage);
	retVal.message = retVal.succeeded ? QString::fromLatin1(newKeyId) : errorMessage;

	return retVal;
}


template<class Operation>
bool CSecretStoreQmlControllerComp::StartOperation(const QString& operationId, Operation&& operation)
{
	if (m_isBusy){
		return false;
	}

	m_isBusy = true;
	Q_EMIT busyChanged();

	// moved, not copied: the passphrase in the operation has one owner that wipes it
	m_threadPool.start([this, operationId, operation = std::move(operation)]() mutable {
		const OperationResult result = operation();

		// OnComponentDestroyed waits for the operation, so this object exists; a call queued after is dropped with it
		QMetaObject::invokeMethod(this, [this, operationId, result](){
			OnOperationFinished(operationId, result);
		}, Qt::QueuedConnection);
	});

	return true;
}


void CSecretStoreQmlControllerComp::OnOperationFinished(const QString& operationId, const OperationResult& result)
{
	if (!result.succeeded){
		SendErrorMessage(0, QStringLiteral("%1 of the secret store failed: %2").arg(operationId, result.message));
	}

	m_isBusy = false;
	m_status = m_secretStoreCompPtr->GetStatus();

	Q_EMIT busyChanged();
	Q_EMIT statusChanged();
	Q_EMIT operationFinished(operationId, result.succeeded, result.message);
}


} // namespace imtserverapp


