// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CJsonSchemaTest.h"


// Qt includes
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

// ImtCore includes
#include <imtbase/CJsonSchema.h>


void CJsonSchemaTest::CheckTest_data()
{
	QTest::addColumn<QByteArray>("schema");
	QTest::addColumn<QByteArray>("value");
	QTest::addColumn<bool>("isValid");

	const QByteArray typeSchema = R"({"type": "object", "properties": {"v": {"type": "integer"}}})";
	QTest::newRow("integer") << typeSchema << QByteArray(R"({"v": 3})") << true;
	QTest::newRow("integer written as a double") << typeSchema << QByteArray(R"({"v": 3.0})") << true;
	QTest::newRow("fraction is not an integer") << typeSchema << QByteArray(R"({"v": 3.5})") << false;
	QTest::newRow("text is not an integer") << typeSchema << QByteArray(R"({"v": "3"})") << false;
	QTest::newRow("missing optional property") << typeSchema << QByteArray(R"({})") << true;
	QTest::newRow("additional property") << typeSchema << QByteArray(R"({"other": 1})") << true;

	const QByteArray strictSchema = R"({"type": "object", "properties": {"v": {"type": ["string", "null"]}}, "required": ["v"], "additionalProperties": false})";
	QTest::newRow("one of the types") << strictSchema << QByteArray(R"({"v": null})") << true;
	QTest::newRow("none of the types") << strictSchema << QByteArray(R"({"v": true})") << false;
	QTest::newRow("missing required property") << strictSchema << QByteArray(R"({})") << false;
	QTest::newRow("not allowed property") << strictSchema << QByteArray(R"({"v": "", "other": 1})") << false;

	const QByteArray numberSchema = R"({"properties": {"v": {"type": "number", "minimum": -1, "maximum": 10}}})";
	QTest::newRow("minimum") << numberSchema << QByteArray(R"({"v": -1})") << true;
	QTest::newRow("less than minimum") << numberSchema << QByteArray(R"({"v": -1.5})") << false;
	QTest::newRow("maximum") << numberSchema << QByteArray(R"({"v": 10})") << true;
	QTest::newRow("more than maximum") << numberSchema << QByteArray(R"({"v": 10.5})") << false;

	const QByteArray textSchema = R"({"properties": {"v": {"type": "string", "minLength": 2, "maxLength": 3, "pattern": "^a"}}})";
	QTest::newRow("text") << textSchema << QByteArray(R"({"v": "abc"})") << true;
	QTest::newRow("too short") << textSchema << QByteArray(R"({"v": "a"})") << false;
	QTest::newRow("too long") << textSchema << QByteArray(R"({"v": "abcd"})") << false;
	QTest::newRow("pattern") << textSchema << QByteArray(R"({"v": "bc"})") << false;

	const QByteArray arraySchema = R"({"properties": {"v": {"type": "array", "minItems": 1, "maxItems": 2, "items": {"enum": ["a", "b"]}}}})";
	QTest::newRow("array") << arraySchema << QByteArray(R"({"v": ["a", "b"]})") << true;
	QTest::newRow("too few elements") << arraySchema << QByteArray(R"({"v": []})") << false;
	QTest::newRow("too many elements") << arraySchema << QByteArray(R"({"v": ["a", "a", "a"]})") << false;
	QTest::newRow("element not in enum") << arraySchema << QByteArray(R"({"v": ["a", "c"]})") << false;

	const QByteArray constSchema = R"({"properties": {"v": {"const": {"a": [1, 2]}}}})";
	QTest::newRow("const") << constSchema << QByteArray(R"({"v": {"a": [1, 2]}})") << true;
	QTest::newRow("not const") << constSchema << QByteArray(R"({"v": {"a": [2, 1]}})") << false;
}


void CJsonSchemaTest::CheckTest()
{
	QFETCH(QByteArray, schema);
	QFETCH(QByteArray, value);
	QFETCH(bool, isValid);

	imtbase::CJsonSchema jsonSchema;
	QString errorMessage;
	QVERIFY2(jsonSchema.ReadFromJson(schema, errorMessage), qPrintable(errorMessage));

	const QJsonDocument document = QJsonDocument::fromJson(value);
	QVERIFY(document.isObject());

	QCOMPARE(jsonSchema.Check(document.object(), errorMessage), isValid);
	QCOMPARE(errorMessage.isEmpty(), isValid);
}


void CJsonSchemaTest::ErrorNamesPlaceButNotValueTest()
{
	imtbase::CJsonSchema schema;
	QString errorMessage;
	QVERIFY2(schema.ReadFromJson(R"({"properties": {"list": {"items": {"properties": {"port": {"type": "integer"}}}}}})", errorMessage), qPrintable(errorMessage));

	const QJsonObject value = QJsonDocument::fromJson(R"({"list": [{"port": 1}, {"port": "confidential"}]})").object();
	QVERIFY(!schema.Check(value, errorMessage));
	QVERIFY2(errorMessage.contains("list") && errorMessage.contains("1") && errorMessage.contains("port"), qPrintable(errorMessage));
	QVERIFY2(!errorMessage.contains("confidential"), qPrintable(errorMessage));
}


void CJsonSchemaTest::NotSupportedSchemaIsRefusedTest_data()
{
	QTest::addColumn<QByteArray>("schema");

	QTest::newRow("not JSON") << QByteArray("{");
	QTest::newRow("not an object") << QByteArray("[]");
	QTest::newRow("unknown keyword") << QByteArray(R"({"oneOf": []})");
	QTest::newRow("unknown keyword of a property") << QByteArray(R"({"properties": {"v": {"format": "date"}}})");
	QTest::newRow("unknown type") << QByteArray(R"({"type": "text"})");
	QTest::newRow("broken pattern") << QByteArray(R"({"pattern": "("})");
	QTest::newRow("wrong minimum") << QByteArray(R"({"minimum": "1"})");
}


void CJsonSchemaTest::NotSupportedSchemaIsRefusedTest()
{
	QFETCH(QByteArray, schema);

	imtbase::CJsonSchema jsonSchema;
	QString errorMessage;
	QVERIFY(!jsonSchema.ReadFromJson(schema, errorMessage));
	QVERIFY(!errorMessage.isEmpty());
	QVERIFY(!jsonSchema.IsValid());
}


void CJsonSchemaTest::SchemaThatIsNotReadAcceptsNothingTest()
{
	const imtbase::CJsonSchema schema;
	QString errorMessage;

	QVERIFY(!schema.IsValid());
	QVERIFY(!schema.Check(QJsonObject(), errorMessage));
	QVERIFY(!errorMessage.isEmpty());
}


I_ADD_TEST(CJsonSchemaTest);


