// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CAuditMessageDbDelegateComp.h>


// Qt includes
#include <QtCore/QTimeZone>
#include <QtSql/QSqlRecord>

// ImtCore includes
#include <imtauth/CAuditMessage.h>
#include <imtbase/IComplexCollectionFilter.h>
#include <imtdb/imtdb.h>


namespace imtauthdb
{


// public methods

// reimplemented (imtdb::ISqlDatabaseObjectDelegate)

istd::IChangeableUniquePtr CAuditMessageDbDelegateComp::CreateObjectFromRecord(
			const QSqlRecord& record,
			const iprm::IParamsSet* dataConfigurationPtr) const
{
	istd::IChangeableUniquePtr objectPtr = BaseClass::CreateObjectFromRecord(record, dataConfigurationPtr);
	if (objectPtr.IsValid()){
		return objectPtr;
	}

	const QString timeColumn = QString::fromUtf8(imtauth::AuditMessageFields::s_time);
	const QString logTypeColumn = QString::fromUtf8(imtauth::AuditMessageFields::s_logType);
	if (!record.contains(timeColumn) || !record.contains(logTypeColumn) || record.value(QStringLiteral("IsFailure")).isNull()){
		return nullptr;
	}

	// A TIMESTAMP column without a zone gives the time as written: in UTC
	QDateTime time = record.value(timeColumn).toDateTime();
	if (!time.isValid()){
		time = QDateTime::fromString(record.value(timeColumn).toString(), Qt::ISODateWithMs);
	}
	time = (time.timeSpec() == Qt::LocalTime) ? QDateTime(time.date(), time.time(), QTimeZone::utc()) : time.toUTC();

	int category = record.value(QString::fromUtf8(imtauth::AuditMessageFields::s_category)).toInt();
	if (category < istd::IInformationProvider::IC_NONE || category > istd::IInformationProvider::IC_CRITICAL){
		category = istd::IInformationProvider::IC_INFO;
	}

	imtauth::CAuditMessage* messagePtr = new imtauth::CAuditMessage(
				record.value(logTypeColumn).toByteArray(),
				istd::IInformationProvider::InformationCategory(category),
				record.value(QString::fromUtf8(imtauth::AuditMessageFields::s_eventId)).toByteArray(),
				record.value(QString::fromUtf8(imtauth::AuditMessageFields::s_text)).toString(),
				record.value(QStringLiteral("Source")).toString(),
				time.isValid() ? &time : nullptr);
	objectPtr.SetPtr(messagePtr);
	messagePtr->SetFailure(record.value(QStringLiteral("IsFailure")).toBool());
	messagePtr->SetProductId(record.value(QStringLiteral("ProductId")).toByteArray());
	messagePtr->SetTenantId(record.value(QString::fromUtf8(imtauth::AuditMessageFields::s_tenantId)).toByteArray());
	messagePtr->SetActorId(record.value(QString::fromUtf8(imtauth::AuditMessageFields::s_actorId)).toByteArray());
	messagePtr->SetSubjectId(record.value(QString::fromUtf8(imtauth::AuditMessageFields::s_subjectId)).toByteArray());

	return objectPtr;
}


CAuditMessageDbDelegateComp::NewObjectQuery CAuditMessageDbDelegateComp::CreateUpdateObjectQueryWithParameters(
			const imtbase::IObjectCollection& /*collection*/,
			const QByteArray& /*objectId*/,
			const istd::IChangeable& /*object*/,
			const imtbase::IOperationContext* /*operationContextPtr*/,
			bool /*useExternDelegate*/) const
{
	// A message of the audit log is never changed
	return NewObjectQuery();
}


QByteArray CAuditMessageDbDelegateComp::CreateUpdateObjectQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const QByteArray& /*objectId*/,
			const istd::IChangeable& /*object*/,
			const imtbase::IOperationContext* /*operationContextPtr*/,
			bool /*useExternDelegate*/) const
{
	// A message of the audit log is never changed
	return QByteArray();
}


QByteArray CAuditMessageDbDelegateComp::CreateDeleteObjectsQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const QByteArrayList& /*objectIds*/,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	// A message of the audit log is never removed
	return QByteArray();
}


QByteArray CAuditMessageDbDelegateComp::CreateDeleteObjectSetQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const iprm::IParamsSet* /*paramsPtr*/,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	// A message of the audit log is never removed
	return QByteArray();
}


QByteArray CAuditMessageDbDelegateComp::CreateResetQuery(const imtbase::IObjectCollection& /*collection*/) const
{
	// The audit log is never emptied
	return QByteArray();
}


QByteArray CAuditMessageDbDelegateComp::CreateRenameObjectQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const QByteArray& /*objectId*/,
			const QString& /*newObjectName*/,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	return QByteArray();
}


QByteArray CAuditMessageDbDelegateComp::CreateDescriptionObjectQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const QByteArray& /*objectId*/,
			const QString& /*description*/,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	return QByteArray();
}


// protected methods

void CAuditMessageDbDelegateComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	// Keep old rows untouched. A NULL outcome is unknown, never a successful operation.
	if (m_databaseEngineCompPtr.IsValid() && TableExists(QString::fromUtf8(GetTableName()))){
		const QString table = GetQuotedTableName();
		if (!imtdb::AddColumnIfMissing(*m_databaseEngineCompPtr, table, QStringLiteral("IsFailure"), QStringLiteral("INTEGER"))
					|| !imtdb::AddColumnIfMissing(*m_databaseEngineCompPtr, table, QStringLiteral("ProductId"), QStringLiteral("TEXT"))
					|| !imtdb::AddColumnIfMissing(*m_databaseEngineCompPtr, table, QStringLiteral("Source"), QStringLiteral("TEXT"))){
			SendErrorMessage(0, QStringLiteral("Could not add the audit message recovery columns"));
		}
	}
}


// reimplemented (imtauthdb::CSerializedObjectDbDelegateCompBase)

istd::IChangeableUniquePtr CAuditMessageDbDelegateComp::CreateDataObject() const
{
	istd::TUniqueInterfacePtr<imtauth::IAuditMessage> objectPtr = m_dataFactoryCompPtr.CreateInstance();

	return objectPtr;
}


bool CAuditMessageDbDelegateComp::GetColumns(const istd::IChangeable& object, Columns& columns) const
{
	const imtauth::IAuditMessage* messagePtr = dynamic_cast<const imtauth::IAuditMessage*>(&object);
	if (messagePtr == nullptr){
		return false;
	}

	columns.append({QStringLiteral("IsFailure"), NumberLiteral(messagePtr->IsFailure() ? 1 : 0)});
	columns.append({QStringLiteral("ProductId"), IdLiteral(messagePtr->GetProductId())});
	columns.append({QStringLiteral("Source"), TextLiteral(messagePtr->GetInformationSource())});
	columns.append({QString::fromUtf8(imtauth::AuditMessageFields::s_logType), IdLiteral(messagePtr->GetLogTypeId())});
	columns.append({QString::fromUtf8(imtauth::AuditMessageFields::s_tenantId), IdLiteral(messagePtr->GetTenantId())});
	columns.append({QString::fromUtf8(imtauth::AuditMessageFields::s_category), NumberLiteral(int(messagePtr->GetInformationCategory()))});
	columns.append({QString::fromUtf8(imtauth::AuditMessageFields::s_eventId), IdLiteral(messagePtr->GetEventId())});
	columns.append({QString::fromUtf8(imtauth::AuditMessageFields::s_actorId), IdLiteral(messagePtr->GetActorId())});
	columns.append({QString::fromUtf8(imtauth::AuditMessageFields::s_subjectId), IdLiteral(messagePtr->GetSubjectId())});
	columns.append({QString::fromUtf8(imtauth::AuditMessageFields::s_text), TextLiteral(messagePtr->GetInformationDescription())});
	columns.append({QString::fromUtf8(imtauth::AuditMessageFields::s_time), TimeLiteral(messagePtr->GetInformationTimeStamp())});

	return true;
}


// reimplemented (imtdb::CSqlDatabaseObjectDelegateCompBase)

bool CAuditMessageDbDelegateComp::CreateTextFilterQuery(const imtbase::IComplexCollectionFilter& collectionFilter, QString& textFilterQuery) const
{
	textFilterQuery.clear();

	const QString text = collectionFilter.GetTextFilter().toLower();
	if (text.isEmpty()){
		return true;
	}

	// ILIKE is not known to SQLite, and LIKE ignores the case only there: both sides are compared in lower case
	QString pattern = text;
	pattern.replace('!', QStringLiteral("!!"));
	pattern.replace('%', QStringLiteral("!%"));
	pattern.replace('_', QStringLiteral("!_"));
	// SqlEncode would turn ';' into the separator of the statements of a script, which a selection keeps
	pattern = imtdb::EscapeSql(pattern);

	QStringList conditions;
	for (const imtbase::IComplexCollectionFilter::FieldInfo& info : collectionFilter.GetFields()){
		if (info.metaInfo.flags & imtbase::IComplexCollectionFilter::SO_TEXT_FILTER){
			conditions << QStringLiteral(R"(LOWER("%1") LIKE '%%2%' ESCAPE '!')").arg(QString::fromUtf8(info.id), pattern);
		}
	}

	textFilterQuery = conditions.join(QStringLiteral(" OR "));

	return true;
}


QString CAuditMessageDbDelegateComp::GetCreationTimeColumn() const
{
	return QString::fromUtf8(imtauth::AuditMessageFields::s_time);
}


} // namespace imtauthdb


