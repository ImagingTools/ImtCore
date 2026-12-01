// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/COAuthRecord.h>


// Qt includes
#include <QtCore/QJsonDocument>

// ACF includes
#include <iser/CArchiveTag.h>
#include <iser/IArchive.h>
#include <istd/CChangeNotifier.h>


namespace imtauth
{


// public methods

COAuthRecord::COAuthRecord(const QJsonObject& data)
	:m_data(data)
{
}


QJsonObject COAuthRecord::GetData() const
{
	return m_data;
}


void COAuthRecord::SetData(const QJsonObject& data)
{
	if (m_data != data){
		istd::CChangeNotifier notifier(this);

		m_data = data;
	}
}


// reimplemented (iser::ISerializable)

bool COAuthRecord::Serialize(iser::IArchive& archive)
{
	istd::CChangeNotifier notifier(archive.IsStoring() ? nullptr : this);

	QString json;
	if (archive.IsStoring()){
		json = QString::fromUtf8(QJsonDocument(m_data).toJson(QJsonDocument::Compact));
	}

	iser::CArchiveTag dataTag("Json", "Fields of the record as JSON", iser::CArchiveTag::TT_LEAF);
	bool retVal = archive.BeginTag(dataTag);
	retVal = retVal && archive.Process(json);
	retVal = retVal && archive.EndTag(dataTag);

	if (retVal && !archive.IsStoring()){
		QJsonParseError parseError;
		const QJsonDocument document = QJsonDocument::fromJson(json.toUtf8(), &parseError);
		if (parseError.error != QJsonParseError::NoError || !document.isObject()){
			return false;
		}

		m_data = document.object();
	}

	return retVal;
}


// reimplemented (istd::IChangeable)

int COAuthRecord::GetSupportedOperations() const
{
	return SO_COPY | SO_CLONE | SO_COMPARE | SO_RESET;
}


bool COAuthRecord::CopyFrom(const IChangeable& object, CompatibilityMode /*mode*/)
{
	const COAuthRecord* sourcePtr = dynamic_cast<const COAuthRecord*>(&object);
	if (sourcePtr == nullptr){
		return false;
	}

	SetData(sourcePtr->m_data);

	return true;
}


bool COAuthRecord::IsEqual(const IChangeable& object) const
{
	const COAuthRecord* sourcePtr = dynamic_cast<const COAuthRecord*>(&object);

	return (sourcePtr != nullptr) && (sourcePtr->m_data == m_data);
}


istd::IChangeableUniquePtr COAuthRecord::CloneMe(CompatibilityMode mode) const
{
	istd::IChangeableUniquePtr clonePtr(new COAuthRecord);
	if (clonePtr->CopyFrom(*this, mode)){
		return clonePtr;
	}

	return nullptr;
}


bool COAuthRecord::ResetData(CompatibilityMode /*mode*/)
{
	SetData(QJsonObject());

	return true;
}


} // namespace imtauth


