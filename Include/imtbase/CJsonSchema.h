// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <QtCore/QString>
#include <QtCore/QStringList>


namespace imtbase
{


/**
	JSON Schema read from a file, for the check of JSON data against it.

	A subset of JSON Schema (draft 2020-12) is supported:
	- \c type (one type or a list of them), \c enum, \c const
	- \c properties, \c required, \c additionalProperties (\c true or \c false)
	- \c items (one schema for all elements), \c minItems, \c maxItems
	- \c minimum, \c maximum
	- \c minLength, \c maxLength, \c pattern
	- \c $schema, \c $id, \c $comment, \c title, \c description, \c default, \c examples: read, without an effect on the check

	A schema with any other keyword is refused when it is read: a rule that is not checked would look like one that is.

	The error messages name the place in the data and the broken rule, never the value: it can be confidential.
*/
class CJsonSchema
{
public:
	/**
		Read a schema. After a failure the schema is not valid.
		\param errorMessage	Reason of the failure.
	*/
	bool ReadFromJson(const QByteArray& json, QString& errorMessage);

	/**
		Read a schema from a file or a resource.
	*/
	bool ReadFromFile(const QString& filePath, QString& errorMessage);

	bool IsValid() const;

	/**
		Check data against the schema. Data are never accepted by a schema that is not valid.
		\param errorMessage	The first broken rule and its place in the data, e.g. "/port: more than the maximum 65535".
	*/
	bool Check(const QJsonValue& data, QString& errorMessage) const;

private:
	static bool CheckSchema(const QJsonValue& schema, const QString& path, QString& errorMessage);
	static bool CheckValue(const QJsonObject& schema, const QJsonValue& value, const QString& path, QString& errorMessage);
	static bool CheckObject(const QJsonObject& schema, const QJsonObject& object, const QString& path, QString& errorMessage);
	static bool CheckArray(const QJsonObject& schema, const QJsonArray& array, const QString& path, QString& errorMessage);
	static bool CheckNumber(const QJsonObject& schema, double number, const QString& path, QString& errorMessage);
	static bool CheckString(const QJsonObject& schema, const QString& text, const QString& path, QString& errorMessage);

	static bool IsInteger(double number);
	static bool IsTypeName(const QJsonValue& value);
	static bool IsOfType(const QJsonValue& value, const QString& typeName);
	static QStringList GetTypeNames(const QJsonValue& type);

	/**
		Get the regular expression of a pattern. Its anchors are its own, as JSON Schema defines it.
	*/
	static QRegularExpression GetPattern(const QJsonValue& pattern);

	/**
		Set the message of an error.
		\return	Always \c false, the result of the check.
	*/
	static bool SetError(const QString& path, const QString& reason, QString& errorMessage);

private:
	QJsonObject m_schema;
	bool m_isValid = false;
};


} // namespace imtbase


