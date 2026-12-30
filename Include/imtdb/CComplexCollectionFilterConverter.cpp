// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdb/CComplexCollectionFilterConverter.h>


// Qt includes
#include <QtCore/QStringList>
#include <QtCore/QUuid>

// ImtCore includes
#include <imtdb/imtdb.h>


namespace imtdb
{


// Common to all threads, so nothing may write to them
const QSet<int> numericTypes({ QMetaType::LongLong, QMetaType::ULongLong, QMetaType::Double, QMetaType::Int });
const QMap<imtbase::IComplexCollectionFilter::FieldOperation, QString> numericOperations({
	{imtbase::IComplexCollectionFilter::FO_EQUAL, "="},
	{imtbase::IComplexCollectionFilter::FO_NOT_EQUAL, "!="},
	{imtbase::IComplexCollectionFilter::FO_LESS, "<"},
	{imtbase::IComplexCollectionFilter::FO_GREATER, ">"},
	{imtbase::IComplexCollectionFilter::FO_NOT_LESS, ">="},
	{imtbase::IComplexCollectionFilter::FO_NOT_GREATER, "<="}});

const QSet<int> stringTypes({ QMetaType::QString, QMetaType::QByteArray });
const QMap<imtbase::IComplexCollectionFilter::FieldOperation, QString> stringOperations({
	{imtbase::IComplexCollectionFilter::FO_EQUAL, "="},
	{imtbase::IComplexCollectionFilter::FO_NOT_EQUAL, "!="},
	{imtbase::IComplexCollectionFilter::FO_LESS, "<"},
	{imtbase::IComplexCollectionFilter::FO_GREATER, ">"},
	{imtbase::IComplexCollectionFilter::FO_NOT_LESS, ">="},
	{imtbase::IComplexCollectionFilter::FO_NOT_GREATER, "<="},
	{imtbase::IComplexCollectionFilter::FO_CONTAINS, "LIKE"},
	{imtbase::IComplexCollectionFilter::FO_STARTS_WITH, "LIKE"}});

const QSet<int> boolTypes({ QMetaType::Bool });
const QMap<imtbase::IComplexCollectionFilter::FieldOperation, QString> boolOperations({
	{imtbase::IComplexCollectionFilter::FO_EQUAL, "="},
	{imtbase::IComplexCollectionFilter::FO_NOT_EQUAL, "!="}});

const QSet<int> dateTypes({ QMetaType::QDateTime, QMetaType::QDate });
const QMap<imtbase::IComplexCollectionFilter::FieldOperation, QString> dateOperations({
	{ imtbase::IComplexCollectionFilter::FO_EQUAL,		 QStringLiteral("=")	},
	{ imtbase::IComplexCollectionFilter::FO_NOT_EQUAL,	 QStringLiteral("!=")	},
	{ imtbase::IComplexCollectionFilter::FO_LESS,		 QStringLiteral("<")	},
	{ imtbase::IComplexCollectionFilter::FO_GREATER,	 QStringLiteral(">")	},
	{ imtbase::IComplexCollectionFilter::FO_NOT_LESS,	 QStringLiteral(">=")	},
	{ imtbase::IComplexCollectionFilter::FO_NOT_GREATER, QStringLiteral("<=")	}
});

const QSet<imtbase::IComplexCollectionFilter::FieldOperation> arrayOperations({
	imtbase::IComplexCollectionFilter::FO_ARRAY_HAS_ANY,
	imtbase::IComplexCollectionFilter::FO_ARRAY_NOT_HAS_ANY,
	imtbase::IComplexCollectionFilter::FO_ARRAY_HAS_ALL,
	imtbase::IComplexCollectionFilter::FO_ARRAY_NOT_HAS_ALL,
	imtbase::IComplexCollectionFilter::FO_ARRAY_IS_EMPTY,
	imtbase::IComplexCollectionFilter::FO_ARRAY_NOT_IS_EMPTY,
	imtbase::IComplexCollectionFilter::FO_ARRAY_ILIKE_ANY,
	imtbase::IComplexCollectionFilter::FO_ARRAY_NOT_ILIKE_ANY
});


QString CComplexCollectionFilterConverter::CreateSqlSortQuery(const imtbase::IComplexCollectionFilter& filter)
{
	QStringList orderParts;

	const imtbase::IComplexCollectionFilter::Fields& fields = filter.GetFields();

	for (const imtbase::IComplexCollectionFilter::FieldInfo& info : fields){
		if (!(info.metaInfo.flags & imtbase::IComplexCollectionFilter::SO_SORT)){
			continue;
		}

		if (info.metaInfo.sortingOrder == imtbase::IComplexCollectionFilter::SO_NO_ORDER){
			continue;
		}

		if (info.id.isEmpty()){
			qWarning() << "Empty field id in sort filter";
			continue;
		}

		QString order;
		switch (info.metaInfo.sortingOrder){
			case imtbase::IComplexCollectionFilter::SO_ASC:
				order = QStringLiteral("ASC");
				break;

			case imtbase::IComplexCollectionFilter::SO_DESC:
				order = QStringLiteral("DESC");
				break;

			default:
				qWarning() << "Unexpected sortingOrder" << imtbase::IComplexCollectionFilter::ToString(info.metaInfo.sortingOrder);
				continue;
		}

		orderParts << QStringLiteral(R"("%1" %2)").arg(info.id, order);
	}

	if (orderParts.isEmpty()){
		return QString();
	}

	return QStringLiteral("ORDER BY %1").arg(orderParts.join(", "));
}



QString CComplexCollectionFilterConverter::CreateSqlFilterQuery(const imtbase::IComplexCollectionFilter& filter, SqlContext sqlContext)
{
	QString retVal = ProcessGroup(filter.GetFilterExpression(), sqlContext);

	retVal = retVal.mid(1, retVal.length() - 2);

	return retVal;
}


QString CComplexCollectionFilterConverter::CreateSqlFilterQuery(
			const imtbase::IComplexCollectionFilter& filter,
			SqlContext sqlContext,
			const FieldRenderer& fieldRenderer)
{
	QString retVal = ProcessGroup(filter.GetFilterExpression(), sqlContext, fieldRenderer ? &fieldRenderer : nullptr);

	retVal = retVal.mid(1, retVal.length() - 2);

	return retVal;
}


QString CComplexCollectionFilterConverter::ProcessColumn(const imtbase::IComplexCollectionFilter::FieldFilter& filter, SqlContext sqlContext)
{
	QString retVal;
	bool isOk = false;

	if (numericTypes.contains(filter.filterValue.typeId()) && numericOperations.contains(filter.filterOperation)){
		QString filterValue;
		QString type;

		switch (filter.filterValue.typeId()){
		case QMetaType::Int:
			filterValue = QString::number(filter.filterValue.toInt(&isOk));
			type = "int";
			break;
		case QMetaType::LongLong:
			filterValue = QString::number(filter.filterValue.toLongLong(&isOk));
			type = "bigint";
			break;
		case QMetaType::ULongLong:
			filterValue = QString::number(filter.filterValue.toULongLong(&isOk));
			// PostgreSQL has no unsigned 64-bit type, and values above INT64_MAX do not fit bigint.
			type = sqlContext == SC_DUCKDB ? "ubigint" : "numeric";
			break;
		case QMetaType::Double:
			filterValue = QString::number(filter.filterValue.toDouble(&isOk));
			type = "decimal";
			break;
		default:
			break;
		}

		if (isOk){
			QString columnExpr = sqlContext != SC_GENERAL ? QStringLiteral(R"(("%1")::%2)").arg(filter.fieldId, type)
											: QStringLiteral(R"("%1")").arg(filter.fieldId);
			retVal = QStringLiteral("%1 %2 %3").arg(columnExpr, numericOperations.value(filter.filterOperation), filterValue);
		}
	}
	else if (stringTypes.contains(filter.filterValue.typeId()) && filter.filterOperation == imtbase::IComplexCollectionFilter::FO_EQUAL_IGNORE_CASE){
		const QString typeCast = sqlContext == SC_POSTGRES ? QStringLiteral("::text") : QString();

		retVal = QStringLiteral(R"(lower(("%1")%2) = lower('%3'))").arg(filter.fieldId, typeCast, SqlEncode(filter.filterValue.toString()));
	}
	else if (stringTypes.contains(filter.filterValue.typeId()) && stringOperations.contains(filter.filterOperation)){
		QString filterValue = SqlEncode(filter.filterValue.toString());

		QString typeCast;
		QString operation = stringOperations.value(filter.filterOperation);
		if (filter.filterOperation == imtbase::IComplexCollectionFilter::FO_CONTAINS
					|| filter.filterOperation == imtbase::IComplexCollectionFilter::FO_STARTS_WITH){
			if (filter.filterOperation == imtbase::IComplexCollectionFilter::FO_CONTAINS){
				filterValue.prepend("%");
			}
			filterValue.append("%");

			switch (sqlContext){
			case SC_GENERAL:
				operation = QStringLiteral("LIKE");
				break;
			case SC_POSTGRES:
			case SC_DUCKDB:
				operation = QStringLiteral("ILIKE");
				break;
			}

			typeCast = sqlContext == SC_POSTGRES ? QStringLiteral("::text") : QString();
		}

		retVal = sqlContext != SC_GENERAL ? QStringLiteral(R"(("%1")%2 %3 '%4')").arg(filter.fieldId, typeCast, operation, filterValue)
							: QStringLiteral(R"("%1" %2 '%3')").arg(filter.fieldId, operation, filterValue);
	}
	else if (boolTypes.contains(filter.filterValue.typeId()) && boolOperations.contains(filter.filterOperation)){
		bool value = filter.filterValue.toBool();
		QString columnExpr = sqlContext != SC_GENERAL ? QStringLiteral(R"(coalesce(("%1")::bool, false))").arg(filter.fieldId)
										: QStringLiteral(R"("%1")").arg(filter.fieldId);
		retVal = QStringLiteral("%1 %2 %3").arg(columnExpr, boolOperations.value(filter.filterOperation), value ? QStringLiteral("true") : QStringLiteral("false"));
	}
	else if (dateTypes.contains(filter.filterValue.typeId()) && dateOperations.contains(filter.filterOperation)){
		QString filterValue;
		if (filter.filterValue.typeId() == QMetaType::QDateTime){
			filterValue = filter.filterValue.toDateTime().toString(Qt::ISODateWithMs);
		}
		else{
			filterValue = filter.filterValue.toDate().toString(Qt::ISODate);
		}

		QString columnExpr = sqlContext != SC_GENERAL ? QStringLiteral(R"(("%1")::timestamp)").arg(filter.fieldId)
														: QStringLiteral(R"("%1")").arg(filter.fieldId);
		retVal = QStringLiteral("%1 %2 '%3'").arg(columnExpr, dateOperations.value(filter.filterOperation), filterValue);
	}
	else if ((sqlContext == SC_POSTGRES || sqlContext == SC_DUCKDB) && arrayOperations.contains(filter.filterOperation)){
		const QString columnExpr = QStringLiteral(R"("%1")").arg(filter.fieldId);
		const bool isDuckDb = sqlContext == SC_DUCKDB;

		switch (filter.filterOperation){
		case imtbase::IComplexCollectionFilter::FO_ARRAY_IS_EMPTY:
			return isDuckDb ? QStringLiteral("coalesce(len(%1), 0) = 0").arg(columnExpr)
							: QStringLiteral("coalesce(jsonb_array_length(%1), 0) = 0").arg(columnExpr);

		case imtbase::IComplexCollectionFilter::FO_ARRAY_NOT_IS_EMPTY:
			return isDuckDb ? QStringLiteral("len(%1) > 0").arg(columnExpr)
							: QStringLiteral("jsonb_array_length(%1) > 0").arg(columnExpr);

		case imtbase::IComplexCollectionFilter::FO_ARRAY_HAS_ANY:
		case imtbase::IComplexCollectionFilter::FO_ARRAY_NOT_HAS_ANY:
		case imtbase::IComplexCollectionFilter::FO_ARRAY_HAS_ALL:
		case imtbase::IComplexCollectionFilter::FO_ARRAY_NOT_HAS_ALL: {
			const QVariantList values = filter.filterValue.toList();
			if (values.isEmpty()){
				return {};
			}

			const bool isAny = filter.filterOperation == imtbase::IComplexCollectionFilter::FO_ARRAY_HAS_ANY ||
						filter.filterOperation == imtbase::IComplexCollectionFilter::FO_ARRAY_NOT_HAS_ANY;
			const bool isNegated = filter.filterOperation == imtbase::IComplexCollectionFilter::FO_ARRAY_NOT_HAS_ANY ||
						filter.filterOperation == imtbase::IComplexCollectionFilter::FO_ARRAY_NOT_HAS_ALL;

			QString expr;

			if (isDuckDb){
				// A DuckDB column is a native list (UUID[], VARCHAR[], INTEGER[], ...). The converter does not know the type of its
				// elements, and a list literal handed to list_has_any/list_has_all has to be of that type, while the literal given
				// to list_contains takes it. So every value is tested on its own: any is an OR of them, all is an AND.
				QStringList containsConditions;
				for (const QVariant& value : values){
					containsConditions << QStringLiteral("list_contains(%1, %2)").arg(columnExpr, ToDuckDbLiteral(value));
				}

				expr = QStringLiteral("(%1)").arg(containsConditions.join(isAny ? QStringLiteral(" OR ") : QStringLiteral(" AND ")));
			}
			else{
				const QString sqlArray = ToSqlArray(values);

				expr = isAny ? QStringLiteral("%1 ?| %2").arg(columnExpr, sqlArray)
							: QStringLiteral("%1 ?& %2").arg(columnExpr, sqlArray);
			}

			if (isNegated){
				expr.prepend("NOT (").append(")");
			}

			return expr;
		}
		case imtbase::IComplexCollectionFilter::FO_ARRAY_ILIKE_ANY:
			case imtbase::IComplexCollectionFilter::FO_ARRAY_NOT_ILIKE_ANY: {
				const QVariantList values = filter.filterValue.toList();
				if (values.isEmpty()){
					return {};
				}

				// The elements of a DuckDB list are of any type (UUID, INTEGER, ...), so they are compared as text.
				const QString elementText = isDuckDb ? QStringLiteral("CAST(elem AS VARCHAR)") : QStringLiteral("elem");

				QStringList likeConditions;
				for (const QVariant& v : values){
					QString pattern = SqlEncode(v.toString());
					likeConditions << QStringLiteral("%1 ILIKE '%%%2%%'").arg(elementText, pattern);
				}

				QString expr;
				if (isDuckDb){
					expr = QStringLiteral("len(list_filter(%1, elem -> %2)) > 0").arg(columnExpr, likeConditions.join(" OR "));
				}
				else{
					expr = QStringLiteral("EXISTS (SELECT 1 FROM jsonb_array_elements_text(%1) AS elem WHERE %2)")
								.arg(columnExpr, likeConditions.join(" OR "));
				}

				if (filter.filterOperation == imtbase::IComplexCollectionFilter::FO_ARRAY_NOT_ILIKE_ANY){
					expr.prepend("NOT (").append(")");
				}

				return expr;
			}

		default:
			break;
		}
	}

	return retVal;
};


QString CComplexCollectionFilterConverter::ProcessGroup(
			const imtbase::IComplexCollectionFilter::FilterExpression& filter,
			SqlContext sqlContext,
			const FieldRenderer* fieldRendererPtr)
{
	QString retVal;
	QString logicOperation;

	switch (filter.logicalOperation){
	case imtbase::IComplexCollectionFilter::LO_AND:
		logicOperation = "AND";
		break;
	case imtbase::IComplexCollectionFilter::LO_OR:
		logicOperation = "OR";
		break;
	}

	if (logicOperation.isEmpty()){
		return retVal;
	}

	for (const imtbase::IComplexCollectionFilter::FieldFilter& fieldFilter : filter.fieldFilters){
		QString retValPart;
		if ((fieldRendererPtr == nullptr) || !(*fieldRendererPtr)(fieldFilter, retValPart)){
			retValPart = ProcessColumn(fieldFilter, sqlContext);
		}

		if (retValPart.isEmpty()){
			continue;
		}

		retVal += retVal.isEmpty() ? retValPart : QStringLiteral(" %1 %2").arg(logicOperation, retValPart);
	}

	for (const imtbase::IComplexCollectionFilter::FilterExpression& groupFilter : filter.filterExpressions){
		QString retValPart = ProcessGroup(groupFilter, sqlContext, fieldRendererPtr);
		if (retValPart.isEmpty()){
			continue;
		}

		retVal += retVal.isEmpty() ? retValPart : QStringLiteral(" %1 %2").arg(logicOperation, retValPart);
	}

	if (!retVal.isEmpty()){
		retVal.prepend("(");
		retVal.append(")");
	}

	return retVal;
};


QString CComplexCollectionFilterConverter::ToSqlArray(const QVariantList& values)
{
	QStringList parts;
	for (const QVariant& v : values){
		if (v.typeId() == QMetaType::QString || v.typeId() == QMetaType::QByteArray){
			parts << QStringLiteral("'%1'").arg(SqlEncode(v.toString()));
		}
		else{
			parts << v.toString();
		}
	}
	return QStringLiteral("ARRAY[%1]").arg(parts.join(QStringLiteral(", ")));
};


QString CComplexCollectionFilterConverter::ToDuckDbLiteral(const QVariant& value)
{
	if (value.typeId() == QMetaType::QUuid){
		return QStringLiteral("'%1'").arg(value.toUuid().toString(QUuid::WithoutBraces));
	}

	if (value.typeId() == QMetaType::QString || value.typeId() == QMetaType::QByteArray){
		return QStringLiteral("'%1'").arg(SqlEncode(value.toString()));
	}

	return value.toString();
}


} // namespace imtdb


