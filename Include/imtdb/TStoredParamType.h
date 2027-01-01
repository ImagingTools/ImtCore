// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QMap>

// ImtCore includes
#include <imtdb/IStoredParamType.h>


namespace imtdb
{


/**
	Basic implementation of IStoredParamType for the parameters with the interface \c Interface.
	The schemas are read from the files <schema directory>/<type ID>.<version>.json, starting with version 1.
*/
template <class Interface>
class TStoredParamType: virtual public IStoredParamType
{
public:
	/**
		\param schemaDirectory	Directory or resource path with the schemas.
	*/
	TStoredParamType(const QByteArray& typeId, int version, const QString& schemaDirectory = QStringLiteral(":/ParamSchemas"));

	// reimplemented (imtdb::IStoredParamType)
	virtual QByteArray GetTypeId() const override;
	virtual int GetVersion() const override;
	virtual const imtbase::CJsonSchema* GetSchema(int version) const override;
	virtual bool IsParamSupported(const iser::ISerializable& param) const override;
	virtual bool GetValue(const iser::ISerializable& param, QJsonObject& value) const override;
	virtual bool SetValue(iser::ISerializable& param, const QJsonObject& value, QString& errorMessage) const override;
	virtual bool MigrateValue(QByteArray& typeId, int& version, QJsonObject& value) const override;
	virtual QString GetLostContent(const iser::ISerializable& param) const override;

protected:
	virtual void ReadParam(const Interface& param, QJsonObject& value) const = 0;
	virtual bool WriteParam(Interface& param, const QJsonObject& value, QString& errorMessage) const = 0;

private:
	QByteArray m_typeId;
	int m_version;
	QMap<int, imtbase::CJsonSchema> m_schemas;
};


// public methods

template <class Interface>
TStoredParamType<Interface>::TStoredParamType(const QByteArray& typeId, int version, const QString& schemaDirectory)
	:m_typeId(typeId),
	m_version(version)
{
	for (int schemaVersion = 1; schemaVersion <= version; ++schemaVersion){
		const QString filePath = QStringLiteral("%1/%2.%3.json").arg(schemaDirectory, QString::fromUtf8(typeId)).arg(schemaVersion);

		imtbase::CJsonSchema schema;
		QString errorMessage;
		if (schema.ReadFromFile(filePath, errorMessage)){
			m_schemas.insert(schemaVersion, schema);
		}
		else{
			// Without its schema no value of the version is read or written
			qCritical().noquote() << "Type of stored parameters" << typeId << "-" << errorMessage;
		}
	}
}


// reimplemented (imtdb::IStoredParamType)

template <class Interface>
QByteArray TStoredParamType<Interface>::GetTypeId() const
{
	return m_typeId;
}


template <class Interface>
int TStoredParamType<Interface>::GetVersion() const
{
	return m_version;
}


template <class Interface>
const imtbase::CJsonSchema* TStoredParamType<Interface>::GetSchema(int version) const
{
	const auto iter = m_schemas.constFind(version);

	return (iter != m_schemas.constEnd()) ? &iter.value() : nullptr;
}


template <class Interface>
bool TStoredParamType<Interface>::IsParamSupported(const iser::ISerializable& param) const
{
	return dynamic_cast<const Interface*>(&param) != nullptr;
}


template <class Interface>
bool TStoredParamType<Interface>::GetValue(const iser::ISerializable& param, QJsonObject& value) const
{
	const Interface* paramPtr = dynamic_cast<const Interface*>(&param);
	if (paramPtr == nullptr){
		return false;
	}

	value = QJsonObject();
	ReadParam(*paramPtr, value);

	return true;
}


template <class Interface>
bool TStoredParamType<Interface>::SetValue(iser::ISerializable& param, const QJsonObject& value, QString& errorMessage) const
{
	Interface* paramPtr = dynamic_cast<Interface*>(&param);
	if (paramPtr == nullptr){
		errorMessage = QStringLiteral("the parameter is not of the type '%1'").arg(QString::fromUtf8(m_typeId));

		return false;
	}

	return WriteParam(*paramPtr, value, errorMessage);
}


template <class Interface>
bool TStoredParamType<Interface>::MigrateValue(QByteArray& /*typeId*/, int& /*version*/, QJsonObject& /*value*/) const
{
	return false;
}


template <class Interface>
QString TStoredParamType<Interface>::GetLostContent(const iser::ISerializable& /*param*/) const
{
	return QString();
}


} // namespace imtdb


