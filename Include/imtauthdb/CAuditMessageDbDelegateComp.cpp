// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CAuditMessageDbDelegateComp.h>


// ImtCore includes
#include <imtbase/IComplexCollectionFilter.h>
#include <imtdb/imtdb.h>


namespace imtauthdb
{


// public methods

// reimplemented (imtdb::ISqlDatabaseObjectDelegate)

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


