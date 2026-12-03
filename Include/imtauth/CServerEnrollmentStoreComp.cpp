// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CServerEnrollmentStoreComp.h>


// Qt includes
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QMutexLocker>
#include <QtCore/QSaveFile>
#include <QtCore/QStandardPaths>


namespace imtauth
{


namespace
{


IServerEnrollmentStore::EnrollmentStatus StatusFromString(const QString& status)
{
	if (status == QStringLiteral("Approved")){
		return IServerEnrollmentStore::ES_APPROVED;
	}
	if (status == QStringLiteral("Rejected")){
		return IServerEnrollmentStore::ES_REJECTED;
	}

	return IServerEnrollmentStore::ES_PENDING;
}


} // namespace


// public methods

// reimplemented (imtauth::IServerEnrollmentStore)

bool CServerEnrollmentStoreComp::GetEnrollment(const QByteArray& clientProductId, Enrollment& enrollment) const
{
	QMutexLocker locker(&m_mutex);

	auto it = m_enrollments.constFind(clientProductId);
	if (it == m_enrollments.constEnd()){
		return false;
	}

	enrollment = *it;

	return true;
}


bool CServerEnrollmentStoreComp::SetEnrollment(const Enrollment& enrollment)
{
	if (enrollment.clientProductId.isEmpty()){
		return false;
	}

	QMutexLocker locker(&m_mutex);

	const bool hasPrevious = m_enrollments.contains(enrollment.clientProductId);
	const Enrollment previous = m_enrollments.value(enrollment.clientProductId);
	m_enrollments.insert(enrollment.clientProductId, enrollment);
	if (!Save()){
		if (hasPrevious){
			m_enrollments.insert(enrollment.clientProductId, previous);
		}
		else{
			m_enrollments.remove(enrollment.clientProductId);
		}

		return false;
	}

	return true;
}


bool CServerEnrollmentStoreComp::SetEnrollmentStatus(const QByteArray& clientProductId, EnrollmentStatus status)
{
	Enrollment enrollment;
	if (!GetEnrollment(clientProductId, enrollment)){
		return false;
	}

	enrollment.status = status;

	return SetEnrollment(enrollment);
}


// protected methods

// reimplemented (icomp::CComponentBase)

void CServerEnrollmentStoreComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	Load();
}


// private methods

QString CServerEnrollmentStoreComp::GetFilePath() const
{
	const QString filePath = *m_filePathAttrPtr;
	if (QFileInfo(filePath).isAbsolute()){
		return filePath;
	}

	return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(filePath);
}


void CServerEnrollmentStoreComp::Load()
{
	QFile file(GetFilePath());
	if (!file.exists()){
		return;
	}

	if (!file.open(QIODevice::ReadOnly)){
		SendErrorMessage(0, QStringLiteral("Unable to read the server enrollments from '%1'").arg(file.fileName()), "CServerEnrollmentStoreComp");

		return;
	}

	const QJsonArray items = QJsonDocument::fromJson(file.readAll()).array();

	QMutexLocker locker(&m_mutex);

	for (const QJsonValue& value : items){
		const QJsonObject item = value.toObject();

		Enrollment enrollment;
		enrollment.clientProductId = item.value("ClientProductId").toString().toUtf8();
		enrollment.productId = item.value("ProductId").toString().toUtf8();
		enrollment.clientId = item.value("ClientId").toString().toUtf8();
		enrollment.productName = item.value("ProductName").toString();
		enrollment.productVersion = item.value("ProductVersion").toString();
		enrollment.secretHash = item.value("SecretHash").toString().toUtf8();
		enrollment.status = StatusFromString(item.value("Status").toString());
		enrollment.firstSeenAt = QDateTime::fromString(item.value("FirstSeenAt").toString(), Qt::ISODate);
		enrollment.lastSeenAt = QDateTime::fromString(item.value("LastSeenAt").toString(), Qt::ISODate);

		if (!enrollment.clientProductId.isEmpty()){
			m_enrollments.insert(enrollment.clientProductId, enrollment);
		}
	}
}


bool CServerEnrollmentStoreComp::Save() const
{
	QJsonArray items;
	for (const Enrollment& enrollment : m_enrollments){
		QJsonObject item;
		item.insert("ClientProductId", QString::fromUtf8(enrollment.clientProductId));
		item.insert("ProductId", QString::fromUtf8(enrollment.productId));
		item.insert("ClientId", QString::fromUtf8(enrollment.clientId));
		item.insert("ProductName", enrollment.productName);
		item.insert("ProductVersion", enrollment.productVersion);
		item.insert("SecretHash", QString::fromUtf8(enrollment.secretHash));
		item.insert("Status", ToString(enrollment.status));
		item.insert("FirstSeenAt", enrollment.firstSeenAt.toString(Qt::ISODate));
		item.insert("LastSeenAt", enrollment.lastSeenAt.toString(Qt::ISODate));
		items.append(item);
	}

	const QString filePath = GetFilePath();
	QDir().mkpath(QFileInfo(filePath).absolutePath());

	QSaveFile file(filePath);
	if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(items).toJson()) < 0 || !file.commit()){
		SendErrorMessage(0, QStringLiteral("Unable to write the server enrollments to '%1'").arg(filePath), "CServerEnrollmentStoreComp");

		return false;
	}

	return true;
}


} // namespace imtauth


