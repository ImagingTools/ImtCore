// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/COAuthRecordDbDelegateComp.h>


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

		QString column = field;
		column[0] = column[0].toUpper();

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


} // namespace imtauthdb


