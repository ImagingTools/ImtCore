// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CServerInstanceDbDelegateComp.h>


// ImtCore includes
#include <imtbase/CComplexCollectionFilter.h>


namespace imtauthdb
{


namespace
{


const QStringList& GetColumnNames()
{
	static const QStringList columnNames = {
		QStringLiteral("Id"),
		QStringLiteral("ProductId"),
		QStringLiteral("ClientProductId"),
		QStringLiteral("InstanceName"),
		QStringLiteral("ProductName"),
		QStringLiteral("ProductVersion"),
		QStringLiteral("HostName"),
		QStringLiteral("Status"),
		QStringLiteral("FirstSeenAt"),
		QStringLiteral("LastSeenAt")
	};

	return columnNames;
}


const QStringList& GetSearchedColumnNames()
{
	static const QStringList columnNames = {
		QStringLiteral("InstanceName"),
		QStringLiteral("ProductName"),
		QStringLiteral("HostName"),
		QStringLiteral("ClientProductId"),
		QStringLiteral("ProductVersion")
	};

	return columnNames;
}


} // namespace


// protected methods

// reimplemented (imtauthdb::CSerializedObjectDbDelegateCompBase)

istd::IChangeableUniquePtr CServerInstanceDbDelegateComp::CreateDataObject() const
{
	istd::TUniqueInterfacePtr<imtauth::IServerInstance> objectPtr = m_dataFactoryCompPtr.CreateInstance();

	return objectPtr;
}


bool CServerInstanceDbDelegateComp::GetColumns(const istd::IChangeable& object, Columns& columns) const
{
	const imtauth::IServerInstance* instancePtr = dynamic_cast<const imtauth::IServerInstance*>(&object);
	if (instancePtr == nullptr){
		return false;
	}

	columns.append({QStringLiteral("ProductId"), TextLiteral(QString::fromUtf8(instancePtr->GetProductId()))});
	columns.append({QStringLiteral("ClientProductId"), TextLiteral(QString::fromUtf8(instancePtr->GetClientProductId()))});
	columns.append({QStringLiteral("InstanceName"), TextLiteral(instancePtr->GetInstanceName())});
	columns.append({QStringLiteral("ProductName"), TextLiteral(instancePtr->GetProductName())});
	columns.append({QStringLiteral("ProductVersion"), TextLiteral(instancePtr->GetProductVersion())});
	columns.append({QStringLiteral("HostName"), TextLiteral(instancePtr->GetHostName())});
	columns.append({QStringLiteral("Status"), TextLiteral(imtauth::ToString(instancePtr->GetStatus()))});
	columns.append({QStringLiteral("FirstSeenAt"), TimeLiteral(instancePtr->GetFirstSeenAt())});
	columns.append({QStringLiteral("LastSeenAt"), TimeLiteral(instancePtr->GetLastSeenAt())});

	return true;
}


// reimplemented (imtdb::CSqlDatabaseObjectDelegateCompBase)

bool CServerInstanceDbDelegateComp::CreateObjectFilterQuery(const imtbase::IComplexCollectionFilter& collectionFilter, QString& filterQuery) const
{
	imtbase::IComplexCollectionFilter::FilterExpression expression = collectionFilter.GetFilterExpression();
	if (!MapExpression(expression)){
		filterQuery = QStringLiteral("(1 = 0)");

		return true;
	}

	imtbase::CComplexCollectionFilter columnFilter;
	columnFilter.SetFilterExpression(expression);

	return BaseClass::CreateObjectFilterQuery(columnFilter, filterQuery);
}


bool CServerInstanceDbDelegateComp::CreateTextFilterQuery(const imtbase::IComplexCollectionFilter& collectionFilter, QString& textFilterQuery) const
{
	textFilterQuery.clear();

	const QString text = collectionFilter.GetTextFilter().trimmed();
	if (text.isEmpty()){
		return true;
	}

	const auto toPattern = [this](QString value){
		value.replace('!', QStringLiteral("!!"));
		value.replace('%', QStringLiteral("!%"));
		value.replace('_', QStringLiteral("!_"));

		return SqlEncode(value);
	};

	// Both sides in lower case for the case of PostgreSQL; LOWER of SQLite keeps letters other than Latin, so the text as typed too
	const QString lowerPattern = toPattern(text.toLower());
	const QString pattern = toPattern(text);

	QStringList conditions;
	for (const QString& columnName : GetSearchedColumnNames()){
		conditions << QStringLiteral(R"(LOWER("%1") LIKE '%%2%' ESCAPE '!')").arg(columnName, lowerPattern);
		if (pattern != lowerPattern){
			conditions << QStringLiteral(R"("%1" LIKE '%%2%' ESCAPE '!')").arg(columnName, pattern);
		}
	}

	textFilterQuery = conditions.join(QStringLiteral(" OR "));

	return true;
}


bool CServerInstanceDbDelegateComp::CreateSortQuery(const imtbase::IComplexCollectionFilter& collectionFilter, QString& sortQuery) const
{
	QStringList orderParts;
	for (const imtbase::IComplexCollectionFilter::FieldInfo& info : collectionFilter.GetFields()){
		if (!(info.metaInfo.flags & imtbase::IComplexCollectionFilter::SO_SORT)){
			continue;
		}

		const QString columnName = GetColumnName(info.id);
		if (columnName.isEmpty()){
			continue;
		}

		if (info.metaInfo.sortingOrder == imtbase::IComplexCollectionFilter::SO_ASC){
			orderParts << QStringLiteral(R"("%1" ASC)").arg(columnName);
		}
		else if (info.metaInfo.sortingOrder == imtbase::IComplexCollectionFilter::SO_DESC){
			orderParts << QStringLiteral(R"("%1" DESC)").arg(columnName);
		}
	}

	if (orderParts.isEmpty()){
		orderParts << QStringLiteral(R"("LastSeenAt" DESC)");
	}

	// Equal values keep their order from page to page
	orderParts << QStringLiteral(R"("Id" ASC)");

	sortQuery = QStringLiteral("ORDER BY ") + orderParts.join(QStringLiteral(", "));

	return true;
}


QString CServerInstanceDbDelegateComp::GetCreationTimeColumn() const
{
	return QStringLiteral("FirstSeenAt");
}


// private methods

QString CServerInstanceDbDelegateComp::GetColumnName(const QByteArray& fieldId)
{
	const QString fieldName = QString::fromUtf8(fieldId);
	for (const QString& columnName : GetColumnNames()){
		if (columnName.compare(fieldName, Qt::CaseInsensitive) == 0){
			return columnName;
		}
	}

	return QString();
}


bool CServerInstanceDbDelegateComp::MapExpression(imtbase::IComplexCollectionFilter::FilterExpression& expression)
{
	for (imtbase::IComplexCollectionFilter::FieldFilter& fieldFilter : expression.fieldFilters){
		const QString columnName = GetColumnName(fieldFilter.fieldId);
		if (columnName.isEmpty()){
			return false;
		}

		fieldFilter.fieldId = columnName.toUtf8();
	}

	for (imtbase::IComplexCollectionFilter::FilterExpression& subExpression : expression.filterExpressions){
		if (!MapExpression(subExpression)){
			return false;
		}
	}

	return true;
}


} // namespace imtauthdb


