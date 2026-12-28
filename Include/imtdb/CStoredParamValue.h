// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QJsonObject>

// ImtCore includes
#include <imtdb/CStoredParamTypes.h>


namespace imtdb
{


/**
	Stored value of a parameter: a JSON object with its type and the version of the type. A parameter set has only a type and a version.

	The error messages tell the reason without the value: it can be confidential.
*/
class CStoredParamValue
{
public:
	/**
		Create the value of a parameter set.
	*/
	CStoredParamValue();

	/**
		\param json	The value as it is in the file. If it is not a JSON object, it cannot be converted.
	*/
	CStoredParamValue(const QByteArray& typeId, int version, const QString& json);

	const QByteArray& GetTypeId() const;
	int GetVersion() const;

	/**
		Get the text for the file, null for a parameter set.
	*/
	QString GetJson() const;

	/**
		Take the value of a parameter. It must match the schema of the type.
	*/
	bool ReadFromParam(const iser::ISerializable& param, const IStoredParamType& type, QString& errorMessage);

	/**
		Set the value of a parameter. The value must be converted to the type before.
	*/
	bool WriteToParam(iser::ISerializable& param, const IStoredParamType& type, QString& errorMessage) const;

	/**
		Tell whether a parameter has this value already. The value must be converted to the type before.
	*/
	bool IsValueOfParam(const iser::ISerializable& param, const IStoredParamType& type) const;

	/**
		Convert the value step by step to the present version of a type.
		Each version is checked against its own schema, so a step gets only data that it was made for.
		\param types	All known types: the value can also have another type than the parameter.
	*/
	bool ConvertToType(const IStoredParamType& type, const CStoredParamTypes& types, QString& errorMessage);

private:
	/**
		Check the value against the schema of its version.
		\param typePtr	Type of the value, \c nullptr if it is not known.
	*/
	bool CheckSchema(const IStoredParamType* typePtr, QString& errorMessage) const;

private:
	QByteArray m_typeId;
	int m_version;
	QJsonObject m_value;
	bool m_hasValue;
};


} // namespace imtdb


