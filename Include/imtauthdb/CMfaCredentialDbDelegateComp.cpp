// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CMfaCredentialDbDelegateComp.h>


// Qt includes
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>

// ACF includes
#include <iser/CJsonMemWriteArchive.h>


namespace imtauthdb
{


// reimplemented (imtauth::IMfaCredentialPersistence)

imtauth::IMfaCredentialPersistence::UpdateResult CMfaCredentialDbDelegateComp::UpdateCredential(
			const QByteArray& userObjectId,
			qint64 expectedRevision,
			const imtauth::IMfaCredential& credential)
{
	if (userObjectId.isEmpty() || credential.GetUserId() != userObjectId){
		return UR_FAILED;
	}

	iser::CJsonMemWriteArchive archive(nullptr, false);
	if (!const_cast<imtauth::IMfaCredential&>(credential).Serialize(archive)){
		SendErrorMessage(0, QStringLiteral("A second factor could not be serialized"), "CMfaCredentialDbDelegateComp");

		return UR_FAILED;
	}

	// The row is changed only if no other request changed it since it was read; RETURNING tells whether it was
	const QByteArray queryText = QStringLiteral(R"(UPDATE %1 SET "Data" = :data, "Revision" = :revision WHERE "Id" = :id AND "Revision" = :expectedRevision RETURNING "Id")")
				.arg(GetQuotedTableName()).toUtf8();

	QVariantMap bindValues;
	bindValues.insert(QStringLiteral(":data"), QString::fromUtf8(archive.GetData()));
	bindValues.insert(QStringLiteral(":revision"), credential.GetRevision());
	bindValues.insert(QStringLiteral(":id"), QString::fromUtf8(userObjectId));
	bindValues.insert(QStringLiteral(":expectedRevision"), expectedRevision);

	QSqlError sqlError;
	QSqlQuery query = m_databaseEngineCompPtr->ExecSqlQuery(queryText, bindValues, &sqlError);
	if (sqlError.isValid() || !query.isActive()){
		SendErrorMessage(0, QStringLiteral("A second factor could not be updated: %1").arg(sqlError.text()), "CMfaCredentialDbDelegateComp");

		return UR_FAILED;
	}

	return query.next() ? UR_UPDATED : UR_CONFLICT;
}


// protected methods

// reimplemented (imtauthdb::CSerializedObjectDbDelegateCompBase)

istd::IChangeableUniquePtr CMfaCredentialDbDelegateComp::CreateDataObject() const
{
	istd::TUniqueInterfacePtr<imtauth::IMfaCredential> objectPtr = m_dataFactoryCompPtr.CreateInstance();

	return objectPtr;
}


bool CMfaCredentialDbDelegateComp::GetColumns(const istd::IChangeable& object, Columns& columns) const
{
	const imtauth::IMfaCredential* credentialPtr = dynamic_cast<const imtauth::IMfaCredential*>(&object);
	if (credentialPtr == nullptr){
		return false;
	}

	columns.append({QStringLiteral("UserId"), TextLiteral(QString::fromUtf8(credentialPtr->GetUserId()))});
	columns.append({QStringLiteral("EnrolledAt"), TimeLiteral(credentialPtr->GetEnrolledAt())});
	columns.append({QStringLiteral("Revision"), QString::number(credentialPtr->GetRevision())});

	return true;
}


} // namespace imtauthdb


