// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdb/CSqliteParamsSetPersistenceComp.h>


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QUuid>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>

// ACF includes
#include <istd/CChangeGroup.h>
#include <istd/CSystem.h>

// ImtCore includes
#include <imtdb/CParamsSetHierarchy.h>
#include <imtdb/imtdb.h>


namespace imtdb
{


namespace
{


/// Type of a set in the file. A set has no value, so there is no schema for it
const QByteArray s_setTypeId = QByteArrayLiteral("ParamsSet");

const QString s_messageSource = QStringLiteral("CSqliteParamsSetPersistenceComp");

constexpr int s_setVersion			= 1;

/// Version of the tables, the 'user_version' of the file
constexpr int s_tablesVersion		= 1;

constexpr int s_maxMigrationSteps	= 1000;


struct Row
{
	QByteArray typeId;
	int version = 0;

	/// Null for a set
	QString value;
};


struct Link
{
	QString childId;
	bool isOwner = false;
};


typedef QPair<QString, QByteArray> LinkId;


/// Contents of a file: the rows by their IDs and the links by the ID of the set and the ID of the parameter in it
struct Content
{
	QMap<QString, Row> rows;
	QMap<LinkId, Link> links;
};


/// Connection to a file for one operation. The operations can run in different threads, so each one has its own connection
class CFileConnection
{
public:
	explicit CFileConnection(const QString& filePath)
		:m_name(QUuid::createUuid().toString())
	{
		QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_name).setDatabaseName(filePath);
	}

	~CFileConnection()
	{
		QSqlDatabase::database(m_name, false).close();
		QSqlDatabase::removeDatabase(m_name);
	}

	QSqlDatabase GetDatabase() const
	{
		return QSqlDatabase::database(m_name, false);
	}

private:
	Q_DISABLE_COPY(CFileConnection)

	QString m_name;
};


bool ExecuteQuery(QSqlQuery& query, const QString& statement, QString& errorMessage, const QVariantMap& bindValues = QVariantMap())
{
	bool isExecuted = query.prepare(statement);

	for (QVariantMap::const_iterator iter = bindValues.constBegin(); iter != bindValues.constEnd(); ++iter){
		query.bindValue(iter.key(), iter.value());
	}

	isExecuted = isExecuted && query.exec();
	if (!isExecuted){
		errorMessage = query.lastError().text();
	}

	return isExecuted;
}


bool ReadTables(const QSqlDatabase& database, Content& content, QString& errorMessage)
{
	QSqlQuery query(database);

	// The transaction gives one state of the file for all queries
	if (!ExecuteQuery(query, QStringLiteral("BEGIN"), errorMessage) || !ExecuteQuery(query, QStringLiteral("PRAGMA user_version"), errorMessage)){
		return false;
	}

	const int tablesVersion = query.next() ? query.value(0).toInt() : 0;
	if (tablesVersion != s_tablesVersion){
		errorMessage = QStringLiteral("version %1 of the parameter tables is not known").arg(tablesVersion);

		return false;
	}

	if (!ExecuteQuery(query, QStringLiteral(R"(SELECT "Id", "TypeId", "TypeVersion", "Value" FROM "Parameters")"), errorMessage)){
		return false;
	}

	while (query.next()){
		content.rows.insert(query.value(0).toString(), {query.value(1).toString().toUtf8(), query.value(2).toInt(), query.value(3).toString()});
	}

	if (!ExecuteQuery(query, QStringLiteral(R"(SELECT "ParentId", "ParameterId", "ChildId", "Kind" FROM "ParameterLinks")"), errorMessage)){
		return false;
	}

	while (query.next()){
		content.links.insert(
					LinkId(query.value(0).toString(), query.value(1).toString().toUtf8()),
					{query.value(2).toString(), query.value(3).toString() == QLatin1StringView("Composition")});
	}

	return true;
}


bool ReadContent(const QString& filePath, Content& content, QString& errorMessage)
{
	const CFileConnection connection(filePath);
	QSqlDatabase database = connection.GetDatabase();
	if (!database.open()){
		errorMessage = database.lastError().text();

		return false;
	}

	return ReadTables(database, content, errorMessage);
}


bool WriteTables(const QSqlDatabase& database, const Content& content, QString& errorMessage)
{
	QFile scriptFile(QStringLiteral(":/SQL/SQLite/CreateParameterTables.sql"));
	if (!scriptFile.open(QIODevice::ReadOnly)){
		errorMessage = QStringLiteral("the script '%1' cannot be opened").arg(scriptFile.fileName());

		return false;
	}

	QStringList statements = SplitSqlStatements(QString::fromUtf8(scriptFile.readAll()));
	statements << QStringLiteral("PRAGMA user_version = %1").arg(s_tablesVersion);

	QSqlQuery query(database);
	for (const QString& statement : std::as_const(statements)){
		if (!ExecuteQuery(query, statement, errorMessage)){
			return false;
		}
	}

	for (QMap<QString, Row>::const_iterator iter = content.rows.constBegin(); iter != content.rows.constEnd(); ++iter){
		if (!ExecuteQuery(
					query,
					QStringLiteral(R"(INSERT INTO "Parameters"("Id", "TypeId", "TypeVersion", "Value") VALUES(:Id, :TypeId, :TypeVersion, :Value))"),
					errorMessage,
					{
						{QStringLiteral(":Id"), iter.key()},
						{QStringLiteral(":TypeId"), QString::fromUtf8(iter->typeId)},
						{QStringLiteral(":TypeVersion"), iter->version},
						{QStringLiteral(":Value"), iter->value}})){
			return false;
		}
	}

	for (QMap<LinkId, Link>::const_iterator iter = content.links.constBegin(); iter != content.links.constEnd(); ++iter){
		if (!ExecuteQuery(
					query,
					QStringLiteral(R"(INSERT INTO "ParameterLinks"("ParentId", "ParameterId", "ChildId", "Kind") VALUES(:ParentId, :ParameterId, :ChildId, :Kind))"),
					errorMessage,
					{
						{QStringLiteral(":ParentId"), iter.key().first},
						{QStringLiteral(":ParameterId"), QString::fromUtf8(iter.key().second)},
						{QStringLiteral(":ChildId"), iter->childId},
						{QStringLiteral(":Kind"), iter->isOwner ? QStringLiteral("Composition") : QStringLiteral("Aggregation")}})){
			return false;
		}
	}

	return true;
}


bool WriteContent(const QString& filePath, const Content& content, QString& errorMessage)
{
	const CFileConnection connection(filePath);
	QSqlDatabase database = connection.GetDatabase();
	if (!database.open()){
		errorMessage = database.lastError().text();

		return false;
	}

	// A transaction that is not finished is cancelled when the connection is closed
	QSqlQuery query(database);

	return		ExecuteQuery(query, QStringLiteral("BEGIN IMMEDIATE"), errorMessage) &&
				WriteTables(database, content, errorMessage) &&
				ExecuteQuery(query, QStringLiteral("COMMIT"), errorMessage);
}


const IStoredParamType* FindType(const QByteArray& typeId, const StoredParamTypes& types)
{
	for (const StoredParamTypePtr& typePtr : types){
		if (typePtr->GetTypeId() == typeId){
			return typePtr.get();
		}
	}

	return nullptr;
}


/**
	Get the value of a row for a type, converted from its version and type step by step.
*/
bool ReadValue(const Row& row, const IStoredParamType& type, const StoredParamTypes& types, QJsonObject& value, QString& errorMessage)
{
	const QJsonDocument document = QJsonDocument::fromJson(row.value.toUtf8());
	if (!document.isObject()){
		errorMessage = QStringLiteral("it is not a JSON object");

		return false;
	}

	value = document.object();

	QByteArray typeId = row.typeId;
	int version = row.version;

	for (int step = 0; step < s_maxMigrationSteps; ++step){
		// Each version is checked against its own schema, so a step gets only data that it was made for
		const IStoredParamType* rowTypePtr = FindType(typeId, types);
		const imtbase::CJsonSchema* schemaPtr = (rowTypePtr != nullptr) ? rowTypePtr->GetSchema(version) : nullptr;
		if (schemaPtr == nullptr){
			errorMessage = QStringLiteral("version %1 of the type '%2' is not known").arg(version).arg(QString::fromUtf8(typeId));

			return false;
		}

		QString schemaErrorMessage;
		if (!schemaPtr->Check(value, schemaErrorMessage)){
			errorMessage = QStringLiteral("it does not match the schema of version %1 of the type '%2': %3")
						.arg(version)
						.arg(QString::fromUtf8(typeId), schemaErrorMessage);

			return false;
		}

		if ((typeId == type.GetTypeId()) && (version == type.GetVersion())){
			return true;
		}

		if (!type.MigrateValue(typeId, version, value)){
			errorMessage = QStringLiteral("there is no conversion from version %1 of the type '%2' to version %3 of the type '%4'")
						.arg(version)
						.arg(QString::fromUtf8(typeId))
						.arg(type.GetVersion())
						.arg(QString::fromUtf8(type.GetTypeId()));

			return false;
		}
	}

	errorMessage = QStringLiteral("the conversion does not end");

	return false;
}


bool CreateRow(const CParamsSetHierarchy::Node& node, Row& row, QString& errorMessage)
{
	if (node.typePtr == nullptr){
		row = {s_setTypeId, s_setVersion, QString()};

		return true;
	}

	QJsonObject value;
	if (!node.typePtr->GetValue(*node.paramPtr, value)){
		errorMessage = QStringLiteral("it cannot be read from the parameter");

		return false;
	}

	row.typeId = node.typePtr->GetTypeId();
	row.version = node.typePtr->GetVersion();

	const imtbase::CJsonSchema* schemaPtr = node.typePtr->GetSchema(row.version);
	QString schemaErrorMessage;
	if ((schemaPtr == nullptr) || !schemaPtr->Check(value, schemaErrorMessage)){
		errorMessage = QStringLiteral("it does not match the schema of version %1 of the type '%2': %3")
					.arg(row.version)
					.arg(QString::fromUtf8(row.typeId), schemaErrorMessage);

		return false;
	}

	row.value = QString::fromUtf8(QJsonDocument(value).toJson(QJsonDocument::Compact));

	return true;
}


Content CreateContent(const CParamsSetHierarchy& hierarchy, QStringList& problems)
{
	Content content;

	const CParamsSetHierarchy::Nodes& nodes = hierarchy.GetNodes();
	for (size_t nodeIndex = 0; nodeIndex < nodes.size(); ++nodeIndex){
		const CParamsSetHierarchy::Node& node = nodes[nodeIndex];

		Row row;
		QString errorMessage;
		if (!CreateRow(node, row, errorMessage)){
			problems << QStringLiteral("%1: the value is not stored: %2").arg(node.path, errorMessage);

			continue;
		}

		content.rows.insert(node.path, row);

		for (int placeIndex = 0; placeIndex < node.places.size(); ++placeIndex){
			const CParamsSetHierarchy::Place& place = node.places[placeIndex];

			content.links.insert(
						LinkId(nodes[size_t(place.parentIndex)].path, place.parameterId),
						{node.path, CParamsSetHierarchy::IsOwner(int(nodeIndex), placeIndex)});
		}
	}

	return content;
}


/// Find the row that a parameter had at its former place
QString FindFormerRow(const QString& formerPath, const Content& content)
{
	const QStringList parameterIds = formerPath.split('/', Qt::SkipEmptyParts);
	if (parameterIds.isEmpty()){
		return QString();
	}

	QString rowId = QStringLiteral("/");
	for (const QString& parameterId : parameterIds){
		rowId = content.links.value(LinkId(rowId, parameterId.toUtf8())).childId;
	}

	return rowId;
}


/**
	Find the rows of the parameters by the links of the sets that have them now: the row can have the path of another place.
	\return	IDs of the rows in the order of the nodes, empty for a parameter without a row.
*/
QStringList FindRows(const CParamsSetHierarchy::Nodes& nodes, const Content& content, const QHash<QString, QString>& formerPaths)
{
	QStringList rowIds(qsizetype(nodes.size()));
	rowIds[0] = nodes[0].path;

	// The row that is owned at one of the places goes first, then one that was only used there
	for (const bool isOwnerRequired : {true, false}){
		for (size_t nodeIndex = 1; nodeIndex < nodes.size(); ++nodeIndex){
			const CParamsSetHierarchy::Node& node = nodes[nodeIndex];
			QString& rowId = rowIds[qsizetype(nodeIndex)];

			for (const CParamsSetHierarchy::Place& place : node.places){
				const Link link = content.links.value(LinkId(rowIds[place.parentIndex], place.parameterId));
				if (rowId.isEmpty() && (link.isOwner || !isOwnerRequired)){
					rowId = link.childId;
				}
			}

			if (rowId.isEmpty()){
				rowId = FindFormerRow(formerPaths.value(node.path), content);
			}
		}
	}

	return rowIds;
}


} // anonymous namespace


// public methods

// reimplemented (ifile::IFilePersistence)

bool CSqliteParamsSetPersistenceComp::IsOperationSupported(
			const istd::IChangeable* dataObjectPtr,
			const QString* filePathPtr,
			int flags,
			bool beQuiet) const
{
	if ((dataObjectPtr != nullptr) && (dynamic_cast<const iprm::IParamsSet*>(dataObjectPtr) == nullptr)){
		if (!beQuiet){
			SendInfoMessage(MI_BAD_OBJECT_TYPE, QStringLiteral("Object is not a parameter set"), s_messageSource);
		}

		return false;
	}

	return BaseClass::IsOperationSupported(dataObjectPtr, filePathPtr, flags, beQuiet);
}


ifile::IFilePersistence::OperationState CSqliteParamsSetPersistenceComp::LoadFromFile(
			istd::IChangeable& data,
			const QString& filePath,
			ibase::IProgressManager* /*progressManagerPtr*/) const
{
	iprm::IParamsSet* paramsSetPtr = dynamic_cast<iprm::IParamsSet*>(&data);
	if (!IsOperationSupported(&data, &filePath, QF_LOAD | QF_FILE, *m_beQuiteOnLoadAttrPtr) || (paramsSetPtr == nullptr)){
		return OS_FAILED;
	}

	Content content;
	QString readErrorMessage;
	if (!ReadContent(filePath, content, readErrorMessage)){
		SendErrorMessage(MI_CANNOT_LOAD, QStringLiteral("Parameters cannot be loaded from '%1': %2").arg(filePath, readErrorMessage), s_messageSource);

		return OS_FAILED;
	}

	const StoredParamTypes types = GetTypes();
	const CParamsSetHierarchy hierarchy(*paramsSetPtr, types);
	const CParamsSetHierarchy::Nodes& nodes = hierarchy.GetNodes();
	const QStringList rowIds = FindRows(nodes, content, GetFormerPaths());

	QStringList problems;

	// The observers of the set get one notification, and only if a parameter is changed
	std::unique_ptr<istd::CChangeGroup> changeGroupPtr;

	for (size_t nodeIndex = 0; nodeIndex < nodes.size(); ++nodeIndex){
		const CParamsSetHierarchy::Node& node = nodes[nodeIndex];
		const QMap<QString, Row>::const_iterator rowIter = content.rows.constFind(rowIds[qsizetype(nodeIndex)]);
		if ((node.typePtr == nullptr) || (rowIter == content.rows.constEnd())){
			continue;
		}

		QJsonObject value;
		QString errorMessage;
		bool isValueUsed = ReadValue(*rowIter, *node.typePtr, types, value, errorMessage);
		if (isValueUsed){
			QJsonObject currentValue;
			if (!node.typePtr->GetValue(*node.paramPtr, currentValue) || (currentValue != value)){
				if (changeGroupPtr == nullptr){
					changeGroupPtr = std::make_unique<istd::CChangeGroup>(paramsSetPtr);
				}

				isValueUsed = node.typePtr->SetValue(*node.paramPtr, value, errorMessage);
			}
		}

		if (!isValueUsed){
			problems << QStringLiteral("%1: the stored value is not used: %2").arg(node.path, errorMessage);
		}
	}

	LogProblems(filePath, problems);

	return OS_OK;
}


ifile::IFilePersistence::OperationState CSqliteParamsSetPersistenceComp::SaveToFile(
			const istd::IChangeable& data,
			const QString& filePath,
			ibase::IProgressManager* /*progressManagerPtr*/) const
{
	if (*m_autoCreatePathAttrPtr && !istd::CSystem::EnsurePathExists(QFileInfo(filePath).absolutePath())){
		SendErrorMessage(MI_FILE_NOT_EXIST, QStringLiteral("The directory of '%1' cannot be created").arg(filePath), s_messageSource);
	}

	const iprm::IParamsSet* paramsSetPtr = dynamic_cast<const iprm::IParamsSet*>(&data);
	if (!IsOperationSupported(&data, &filePath, QF_SAVE | QF_FILE, false) || (paramsSetPtr == nullptr)){
		return OS_FAILED;
	}

	// The set is not changed: the hierarchy has editable parameters because the same one is used for loading
	const StoredParamTypes types = GetTypes();
	const CParamsSetHierarchy hierarchy(const_cast<iprm::IParamsSet&>(*paramsSetPtr), types);

	QStringList problems = hierarchy.GetProblems();
	const Content content = CreateContent(hierarchy, problems);

	QString errorMessage;
	if (!WriteContent(filePath, content, errorMessage)){
		SendErrorMessage(MI_CANNOT_SAVE, QStringLiteral("Parameters cannot be saved to '%1': %2").arg(filePath, errorMessage), s_messageSource);

		return OS_FAILED;
	}

	LogProblems(filePath, problems);

	return OS_OK;
}


// private methods

StoredParamTypes CSqliteParamsSetPersistenceComp::GetTypes() const
{
	// They have no state, only the schemas
	static const StoredParamTypes standardTypes = CreateStandardParamTypes();

	StoredParamTypes types;
	for (int index = 0; index < m_parameterTypesCompPtr.GetCount(); ++index){
		const IStoredParamType* typePtr = m_parameterTypesCompPtr[index];
		if (typePtr != nullptr){
			// The type belongs to its component
			types.push_back(StoredParamTypePtr(typePtr, [](const IStoredParamType*){}));
		}
	}

	types.insert(types.end(), standardTypes.begin(), standardTypes.end());

	return types;
}


QHash<QString, QString> CSqliteParamsSetPersistenceComp::GetFormerPaths() const
{
	QHash<QString, QString> formerPaths;

	if (m_movedFromAttrPtr.GetCount() != m_movedToAttrPtr.GetCount()){
		SendErrorMessage(MI_CANNOT_LOAD, QStringLiteral("'MovedFrom' and 'MovedTo' must have the same number of paths, they are not used"), s_messageSource);

		return formerPaths;
	}

	for (int index = 0; index < m_movedToAttrPtr.GetCount(); ++index){
		formerPaths.insert(m_movedToAttrPtr[index], m_movedFromAttrPtr[index]);
	}

	return formerPaths;
}


void CSqliteParamsSetPersistenceComp::LogProblems(const QString& filePath, const QStringList& problems) const
{
	for (const QString& problem : problems){
		SendWarningMessage(0, QStringLiteral("Parameter file '%1', %2").arg(filePath, problem), s_messageSource);
	}
}


} // namespace imtdb


