// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtbase/CJsonSchema.h>


// STL includes
#include <cmath>

// Qt includes
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QRegularExpression>
#include <QtCore/QStringList>


namespace imtbase
{


namespace
{


/// Kind of the value that a keyword of a schema must have
enum KeywordKind
{
	KK_ANY,
	KK_TEXT,
	KK_NUMBER,
	KK_COUNT,
	KK_LIST,
	KK_FLAG,
	KK_TYPE,
	KK_PATTERN,
	KK_SCHEMA,
	KK_SCHEMA_MAP
};


struct Keyword
{
	QLatin1StringView name;
	KeywordKind kind;
};


constexpr Keyword s_keywords[] = {
	{QLatin1StringView("$schema"), KK_TEXT},
	{QLatin1StringView("$id"), KK_TEXT},
	{QLatin1StringView("$comment"), KK_TEXT},
	{QLatin1StringView("title"), KK_TEXT},
	{QLatin1StringView("description"), KK_TEXT},
	{QLatin1StringView("default"), KK_ANY},
	{QLatin1StringView("examples"), KK_LIST},
	{QLatin1StringView("type"), KK_TYPE},
	{QLatin1StringView("enum"), KK_LIST},
	{QLatin1StringView("const"), KK_ANY},
	{QLatin1StringView("properties"), KK_SCHEMA_MAP},
	{QLatin1StringView("required"), KK_LIST},
	{QLatin1StringView("additionalProperties"), KK_FLAG},
	{QLatin1StringView("items"), KK_SCHEMA},
	{QLatin1StringView("minItems"), KK_COUNT},
	{QLatin1StringView("maxItems"), KK_COUNT},
	{QLatin1StringView("minimum"), KK_NUMBER},
	{QLatin1StringView("maximum"), KK_NUMBER},
	{QLatin1StringView("minLength"), KK_COUNT},
	{QLatin1StringView("maxLength"), KK_COUNT},
	{QLatin1StringView("pattern"), KK_PATTERN}
};


} // anonymous namespace


// public methods

bool CJsonSchema::ReadFromJson(const QByteArray& json, QString& errorMessage)
{
	m_schema = QJsonObject();
	m_isValid = false;

	QJsonParseError parseError;
	const QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
	if (parseError.error != QJsonParseError::NoError){
		errorMessage = parseError.errorString();

		return false;
	}

	if (!document.isObject()){
		errorMessage = QStringLiteral("The schema is not a JSON object");

		return false;
	}

	if (!CheckSchema(document.object(), QString(), errorMessage)){
		return false;
	}

	m_schema = document.object();
	m_isValid = true;

	return true;
}


bool CJsonSchema::ReadFromFile(const QString& filePath, QString& errorMessage)
{
	QFile file(filePath);
	if (!file.open(QIODevice::ReadOnly)){
		m_schema = QJsonObject();
		m_isValid = false;

		errorMessage = QStringLiteral("The schema '%1' cannot be opened: %2").arg(filePath, file.errorString());

		return false;
	}

	if (!ReadFromJson(file.readAll(), errorMessage)){
		errorMessage = QStringLiteral("The schema '%1' cannot be used: %2").arg(filePath, errorMessage);

		return false;
	}

	return true;
}


bool CJsonSchema::IsValid() const
{
	return m_isValid;
}


bool CJsonSchema::Check(const QJsonValue& data, QString& errorMessage) const
{
	if (!m_isValid){
		errorMessage = QStringLiteral("There is no valid schema");

		return false;
	}

	return CheckValue(m_schema, data, QString(), errorMessage);
}


// private static methods

bool CJsonSchema::CheckSchema(const QJsonValue& schema, const QString& path, QString& errorMessage)
{
	if (!schema.isObject()){
		return SetError(path, QStringLiteral("a schema must be a JSON object"), errorMessage);
	}

	const QJsonObject schemaObject = schema.toObject();
	for (QJsonObject::const_iterator iter = schemaObject.constBegin(); iter != schemaObject.constEnd(); ++iter){
		const QString keywordPath = path + QLatin1Char('/') + iter.key();

		const Keyword* keywordPtr = nullptr;
		for (const Keyword& keyword : s_keywords){
			if (iter.key() == keyword.name){
				keywordPtr = &keyword;
				break;
			}
		}

		if (keywordPtr == nullptr){
			return SetError(keywordPath, QStringLiteral("this keyword is not supported"), errorMessage);
		}

		const QJsonValue value = iter.value();
		bool isAllowed = true;

		switch (keywordPtr->kind){
		case KK_TEXT:
			isAllowed = value.isString();
			break;

		case KK_NUMBER:
			isAllowed = value.isDouble();
			break;

		case KK_COUNT:
			isAllowed = value.isDouble() && IsInteger(value.toDouble()) && (value.toDouble() >= 0);
			break;

		case KK_LIST:
			isAllowed = value.isArray();
			break;

		case KK_FLAG:
			isAllowed = value.isBool();
			break;

		case KK_TYPE:
			if (value.isArray()){
				const QJsonArray types = value.toArray();
				isAllowed = !types.isEmpty();
				for (const QJsonValue& type : types){
					isAllowed = isAllowed && IsTypeName(type);
				}
			}
			else{
				isAllowed = IsTypeName(value);
			}
			break;

		case KK_PATTERN:
			isAllowed = value.isString() && GetPattern(value).isValid();
			break;

		case KK_SCHEMA:
			if (!CheckSchema(value, keywordPath, errorMessage)){
				return false;
			}
			break;

		case KK_SCHEMA_MAP:
			isAllowed = value.isObject();
			if (isAllowed){
				const QJsonObject schemas = value.toObject();
				for (QJsonObject::const_iterator schemaIter = schemas.constBegin(); schemaIter != schemas.constEnd(); ++schemaIter){
					if (!CheckSchema(schemaIter.value(), keywordPath + QLatin1Char('/') + schemaIter.key(), errorMessage)){
						return false;
					}
				}
			}
			break;

		case KK_ANY:
			break;
		}

		if (!isAllowed){
			return SetError(keywordPath, QStringLiteral("the value of this keyword is not allowed"), errorMessage);
		}
	}

	return true;
}


bool CJsonSchema::CheckValue(const QJsonObject& schema, const QJsonValue& value, const QString& path, QString& errorMessage)
{
	if (schema.contains(QLatin1StringView("type"))){
		const QStringList typeNames = GetTypeNames(schema.value(QLatin1StringView("type")));

		bool isTypeAllowed = false;
		for (const QString& typeName : typeNames){
			isTypeAllowed = isTypeAllowed || IsOfType(value, typeName);
		}

		if (!isTypeAllowed){
			return SetError(path, QStringLiteral("not of the type %1").arg(typeNames.join(QStringLiteral(" or "))), errorMessage);
		}
	}

	if (schema.contains(QLatin1StringView("const")) && (value != schema.value(QLatin1StringView("const")))){
		return SetError(path, QStringLiteral("not the constant of the schema"), errorMessage);
	}

	if (schema.contains(QLatin1StringView("enum")) && !schema.value(QLatin1StringView("enum")).toArray().contains(value)){
		return SetError(path, QStringLiteral("not one of the allowed values"), errorMessage);
	}

	switch (value.type()){
	case QJsonValue::Object:
		return CheckObject(schema, value.toObject(), path, errorMessage);

	case QJsonValue::Array:
		return CheckArray(schema, value.toArray(), path, errorMessage);

	case QJsonValue::Double:
		return CheckNumber(schema, value.toDouble(), path, errorMessage);

	case QJsonValue::String:
		return CheckString(schema, value.toString(), path, errorMessage);

	default:
		return true;
	}
}


bool CJsonSchema::CheckObject(const QJsonObject& schema, const QJsonObject& object, const QString& path, QString& errorMessage)
{
	const QJsonArray requiredNames = schema.value(QLatin1StringView("required")).toArray();
	for (const QJsonValue& name : requiredNames){
		if (!object.contains(name.toString())){
			return SetError(path, QStringLiteral("the property '%1' is missing").arg(name.toString()), errorMessage);
		}
	}

	const QJsonObject properties = schema.value(QLatin1StringView("properties")).toObject();
	const bool areOthersAllowed = schema.value(QLatin1StringView("additionalProperties")).toBool(true);

	for (QJsonObject::const_iterator iter = object.constBegin(); iter != object.constEnd(); ++iter){
		const QString propertyPath = path + QLatin1Char('/') + iter.key();

		if (properties.contains(iter.key())){
			if (!CheckValue(properties.value(iter.key()).toObject(), iter.value(), propertyPath, errorMessage)){
				return false;
			}
		}
		else if (!areOthersAllowed){
			return SetError(propertyPath, QStringLiteral("this property is not allowed"), errorMessage);
		}
	}

	return true;
}


bool CJsonSchema::CheckArray(const QJsonObject& schema, const QJsonArray& array, const QString& path, QString& errorMessage)
{
	const QJsonValue minItems = schema.value(QLatin1StringView("minItems"));
	if (minItems.isDouble() && (double(array.size()) < minItems.toDouble())){
		return SetError(path, QStringLiteral("fewer elements than the minimum %1").arg(minItems.toInteger()), errorMessage);
	}

	const QJsonValue maxItems = schema.value(QLatin1StringView("maxItems"));
	if (maxItems.isDouble() && (double(array.size()) > maxItems.toDouble())){
		return SetError(path, QStringLiteral("more elements than the maximum %1").arg(maxItems.toInteger()), errorMessage);
	}

	const QJsonValue itemSchema = schema.value(QLatin1StringView("items"));
	if (itemSchema.isObject()){
		for (int index = 0; index < array.size(); ++index){
			if (!CheckValue(itemSchema.toObject(), array.at(index), path + QLatin1Char('/') + QString::number(index), errorMessage)){
				return false;
			}
		}
	}

	return true;
}


bool CJsonSchema::CheckNumber(const QJsonObject& schema, double number, const QString& path, QString& errorMessage)
{
	const QJsonValue minimum = schema.value(QLatin1StringView("minimum"));
	if (minimum.isDouble() && (number < minimum.toDouble())){
		return SetError(path, QStringLiteral("less than the minimum %1").arg(minimum.toDouble(), 0, 'g', 15), errorMessage);
	}

	const QJsonValue maximum = schema.value(QLatin1StringView("maximum"));
	if (maximum.isDouble() && (number > maximum.toDouble())){
		return SetError(path, QStringLiteral("more than the maximum %1").arg(maximum.toDouble(), 0, 'g', 15), errorMessage);
	}

	return true;
}


bool CJsonSchema::CheckString(const QJsonObject& schema, const QString& text, const QString& path, QString& errorMessage)
{
	// JSON Schema counts characters, not UTF-16 units
	const QJsonValue minLength = schema.value(QLatin1StringView("minLength"));
	const QJsonValue maxLength = schema.value(QLatin1StringView("maxLength"));
	if (minLength.isDouble() || maxLength.isDouble()){
		const qsizetype length = text.toUcs4().size();

		if (minLength.isDouble() && (double(length) < minLength.toDouble())){
			return SetError(path, QStringLiteral("shorter than the minimum length %1").arg(minLength.toInteger()), errorMessage);
		}

		if (maxLength.isDouble() && (double(length) > maxLength.toDouble())){
			return SetError(path, QStringLiteral("longer than the maximum length %1").arg(maxLength.toInteger()), errorMessage);
		}
	}

	const QJsonValue pattern = schema.value(QLatin1StringView("pattern"));
	if (pattern.isString() && !GetPattern(pattern).match(text).hasMatch()){
		return SetError(path, QStringLiteral("does not match the pattern"), errorMessage);
	}

	return true;
}


bool CJsonSchema::IsInteger(double number)
{
	return std::isfinite(number) && (std::floor(number) == number);
}


bool CJsonSchema::IsTypeName(const QJsonValue& value)
{
	static const QStringList typeNames = {
				QStringLiteral("null"),
				QStringLiteral("boolean"),
				QStringLiteral("integer"),
				QStringLiteral("number"),
				QStringLiteral("string"),
				QStringLiteral("array"),
				QStringLiteral("object")};

	return value.isString() && typeNames.contains(value.toString());
}


bool CJsonSchema::IsOfType(const QJsonValue& value, const QString& typeName)
{
	switch (value.type()){
	case QJsonValue::Null:
		return typeName == QLatin1StringView("null");

	case QJsonValue::Bool:
		return typeName == QLatin1StringView("boolean");

	case QJsonValue::Double:
		return (typeName == QLatin1StringView("number")) || ((typeName == QLatin1StringView("integer")) && IsInteger(value.toDouble()));

	case QJsonValue::String:
		return typeName == QLatin1StringView("string");

	case QJsonValue::Array:
		return typeName == QLatin1StringView("array");

	case QJsonValue::Object:
		return typeName == QLatin1StringView("object");

	default:
		return false;
	}
}


QStringList CJsonSchema::GetTypeNames(const QJsonValue& type)
{
	if (type.isString()){
		return {type.toString()};
	}

	QStringList retVal;
	const QJsonArray types = type.toArray();
	for (const QJsonValue& typeName : types){
		retVal << typeName.toString();
	}

	return retVal;
}


QRegularExpression CJsonSchema::GetPattern(const QJsonValue& pattern)
{
	return QRegularExpression(pattern.toString(), QRegularExpression::UseUnicodePropertiesOption);
}


bool CJsonSchema::SetError(const QString& path, const QString& reason, QString& errorMessage)
{
	errorMessage = QStringLiteral("%1: %2").arg(path.isEmpty() ? QStringLiteral("/") : path, reason);

	return false;
}


} // namespace imtbase


