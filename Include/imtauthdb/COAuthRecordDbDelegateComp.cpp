// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/COAuthRecordDbDelegateComp.h>

// ImtCore includes
#include <imtdb/imtdb.h>


namespace imtauthdb
{


// protected methods

// reimplemented (CSerializedObjectDbDelegateCompBase)

istd::IChangeableUniquePtr COAuthRecordDbDelegateComp::CreateDataObject() const
{
	istd::TUniqueInterfacePtr<iser::ISerializable> objectPtr = m_recordFactoryCompPtr.CreateInstance();

	return objectPtr;
}


bool COAuthRecordDbDelegateComp::GetColumns(const istd::IChangeable& object, Columns& columns) const
{
	const imtauth::COAuthRecord* recordPtr = dynamic_cast<const imtauth::COAuthRecord*>(&object);
	if (recordPtr == nullptr){
		return false;
	}

	const QJsonObject data = recordPtr->GetData();
	for (int index = 0; index < m_indexedFieldsAttrPtr.GetCount(); ++index){
		const QString field = QString::fromUtf8(m_indexedFieldsAttrPtr[index]);
		if (field.isEmpty()){
			continue;
		}

		const QString column = GetColumnName(m_indexedFieldsAttrPtr[index]);

		const QJsonValue value = data.value(field);
		if (value.isBool()){
			columns.append({column, NumberLiteral(value.toBool() ? 1 : 0)});
		}
		else{
			columns.append({column, TextLiteral(value.toString())});
		}
	}

	return true;
}


// reimplemented (imtdb::CSqlDatabaseObjectDelegateCompBase)

bool COAuthRecordDbDelegateComp::CreateTableIfNeeded()
{
	if (!BaseClass::CreateTableIfNeeded()){
		return false;
	}

	const QString tableName = QString::fromUtf8(*m_tableNameAttrPtr);
	if (!m_databaseEngineCompPtr.IsValid() || !TableExists(tableName)){
		return true;
	}

	// The records stored before a field was indexed have an empty value, as those stored without it
	bool isChanged = false;
	for (int index = 0; index < m_indexedFieldsAttrPtr.GetCount(); ++index){
		const QString column = GetColumnName(m_indexedFieldsAttrPtr[index]);
		bool hasColumn = column.isEmpty();
		if (		!imtdb::HasColumn(*m_databaseEngineCompPtr, GetQuotedTableName(), column, hasColumn)
					|| (!column.isEmpty() && !imtdb::AddColumnIfMissing(*m_databaseEngineCompPtr, GetQuotedTableName(), column, QStringLiteral("TEXT"), QStringLiteral("''")))){
			SendErrorMessage(0, QStringLiteral("The column '%1' could not be added to the table '%2'").arg(column, tableName));

			return false;
		}

		isChanged = isChanged || !hasColumn;
	}

	// The script makes the missing indexes of the new columns
	const QByteArray scriptPath = m_createTableScriptPathAttrPtr.IsValid() ? *m_createTableScriptPathAttrPtr : QByteArray();

	return !isChanged || scriptPath.isEmpty() || ExecuteTableScript(scriptPath, tableName);
}


// private methods

QString COAuthRecordDbDelegateComp::GetColumnName(const QByteArray& field)
{
	QString retVal = QString::fromUtf8(field);
	if (!retVal.isEmpty()){
		retVal[0] = retVal[0].toUpper();
	}

	return retVal;
}


} // namespace imtauthdb


