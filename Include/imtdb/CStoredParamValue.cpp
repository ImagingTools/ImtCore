// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdb/CStoredParamValue.h>


// Qt includes
#include <QtCore/QJsonDocument>


namespace imtdb
{


namespace
{


/// Type of a set. A set has no value, so there is no schema for it
const QByteArray s_setTypeId = QByteArrayLiteral("ParamsSet");

constexpr int s_setVersion			= 1;
constexpr int s_maxConversionSteps	= 1000;


} // anonymous namespace


// public methods

CStoredParamValue::CStoredParamValue()
	:m_typeId(s_setTypeId),
	m_version(s_setVersion),
	m_hasValue(false)
{
}


CStoredParamValue::CStoredParamValue(const QByteArray& typeId, int version, const QString& json)
	:m_typeId(typeId),
	m_version(version)
{
	const QJsonDocument document = QJsonDocument::fromJson(json.toUtf8());

	m_value = document.object();
	m_hasValue = document.isObject();
}


const QByteArray& CStoredParamValue::GetTypeId() const
{
	return m_typeId;
}


int CStoredParamValue::GetVersion() const
{
	return m_version;
}


QString CStoredParamValue::GetJson() const
{
	return m_hasValue ? QString::fromUtf8(QJsonDocument(m_value).toJson(QJsonDocument::Compact)) : QString();
}


bool CStoredParamValue::ReadFromParam(const iser::ISerializable& param, const IStoredParamType& type, QString& errorMessage)
{
	m_typeId = type.GetTypeId();
	m_version = type.GetVersion();
	m_hasValue = type.GetValue(param, m_value);
	if (!m_hasValue){
		errorMessage = QStringLiteral("it cannot be read from the parameter");

		return false;
	}

	return CheckSchema(&type, errorMessage);
}


bool CStoredParamValue::WriteToParam(iser::ISerializable& param, const IStoredParamType& type, QString& errorMessage) const
{
	return type.SetValue(param, m_value, errorMessage);
}


bool CStoredParamValue::IsValueOfParam(const iser::ISerializable& param, const IStoredParamType& type) const
{
	QJsonObject paramValue;

	return type.GetValue(param, paramValue) && (paramValue == m_value);
}


bool CStoredParamValue::ConvertToType(const IStoredParamType& type, const CStoredParamTypes& types, QString& errorMessage)
{
	if (!m_hasValue){
		errorMessage = QStringLiteral("it is not a JSON object");

		return false;
	}

	for (int step = 0; step < s_maxConversionSteps; ++step){
		if (!CheckSchema(types.FindType(m_typeId), errorMessage)){
			return false;
		}

		if ((m_typeId == type.GetTypeId()) && (m_version == type.GetVersion())){
			return true;
		}

		if (!type.MigrateValue(m_typeId, m_version, m_value)){
			errorMessage = QStringLiteral("there is no conversion from version %1 of the type '%2' to version %3 of the type '%4'")
						.arg(m_version)
						.arg(QString::fromUtf8(m_typeId))
						.arg(type.GetVersion())
						.arg(QString::fromUtf8(type.GetTypeId()));

			return false;
		}
	}

	errorMessage = QStringLiteral("the conversion does not end");

	return false;
}


// private methods

bool CStoredParamValue::CheckSchema(const IStoredParamType* typePtr, QString& errorMessage) const
{
	const imtbase::CJsonSchema* schemaPtr = (typePtr != nullptr) ? typePtr->GetSchema(m_version) : nullptr;
	if (schemaPtr == nullptr){
		errorMessage = QStringLiteral("version %1 of the type '%2' is not known").arg(m_version).arg(QString::fromUtf8(m_typeId));

		return false;
	}

	QString schemaErrorMessage;
	if (!schemaPtr->Check(m_value, schemaErrorMessage)){
		errorMessage = QStringLiteral("it does not match the schema of version %1 of the type '%2': %3")
					.arg(m_version)
					.arg(QString::fromUtf8(m_typeId), schemaErrorMessage);

		return false;
	}

	return true;
}


} // namespace imtdb


