// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdb/CParamsSetStore.h>


// STL includes
#include <algorithm>
#include <memory>

// Qt includes
#include <QtCore/QFile>
#include <QtCore/QJsonDocument>
#include <QtCore/QSet>
#include <QtCore/QUuid>
#include <QtSql/QSqlError>

// ACF includes
#include <istd/CChangeGroup.h>
#include <iser/CJsonMemWriteArchive.h>
#include <iprm/ISelectionParam.h>

// ImtCore includes
#include <imtcrypt/ISecretParam.h>
#include <imtcrypt/ISecretTextParam.h>
#include <imtdb/IDatabaseEngine.h>
#include <imtdb/imtdb.h>


namespace imtdb
{


namespace
{


/// Type of a set in the database. A set has no value, its version is the one of this storage
const QByteArray s_setTypeId = QByteArrayLiteral("ParamsSet");

constexpr int s_setVersion			= 1;
constexpr int s_maxMigrationSteps	= 1000;


/// Two parameters are the same one if they are the same object, whatever interface they were given with
const void* GetIdentity(const iser::ISerializable& param)
{
	return dynamic_cast<const void*>(&param);
}


/**
	Tell what a parameter would write to a settings file. Some parameters are not made to be stored and write nothing, a secret in a
	secret store writes an empty value.
	\return	\c false if the parameter cannot be serialized.
*/
bool GetSerializedContent(iser::ISerializable& param, QJsonObject& content)
{
	iser::CJsonMemWriteArchive archive(nullptr, false);
	if (!param.Serialize(archive)){
		return false;
	}

	content = QJsonDocument::fromJson(archive.GetData()).object();

	return true;
}


QString GetProblem(const QString& path, const QString& text)
{
	return QStringLiteral("%1: %2").arg(path, text);
}


} // anonymous namespace


// public methods

CParamsSetStore::CParamsSetStore(
			const IDatabaseEngine& databaseEngine,
			const ParamsSetInfos& paramsSets,
			const StoredParamTypes& additionalTypes)
	:m_databaseEngine(databaseEngine),
	m_paramsSets(paramsSets),
	m_types(additionalTypes),
	m_dataVersion(-1)
{
	const StoredParamTypes standardTypes = CreateStandardParamTypes();
	m_types.insert(m_types.end(), standardTypes.begin(), standardTypes.end());
}


void CParamsSetStore::SetMovedParameters(const QHash<QString, QString>& formerPaths)
{
	m_formerPaths = formerPaths;
}


bool CParamsSetStore::EnsureTables(QStringList& problems) const
{
	if (m_databaseEngine.GetDatabaseDriverId().compare(QByteArrayLiteral("QSQLITE"), Qt::CaseInsensitive) != 0){
		problems << QStringLiteral("Parameter sets can be stored in a SQLite database only");

		return false;
	}

	QFile scriptFile(GetSqlResourcePath(m_databaseEngine, QStringLiteral("CreateParameterTables.sql")));
	if (!scriptFile.open(QIODevice::ReadOnly)){
		problems << QStringLiteral("The script '%1' cannot be opened").arg(scriptFile.fileName());

		return false;
	}

	const QStringList statements = SplitSqlStatements(QString::fromUtf8(scriptFile.readAll()));
	for (const QString& statement : statements){
		if (!ExecuteQuery(statement.toUtf8(), QVariantMap(), problems)){
			return false;
		}
	}

	return true;
}


bool CParamsSetStore::FindParamsSets(bool& isFound, QStringList& problems) const
{
	isFound = false;

	for (const ParamsSetInfo& info : m_paramsSets){
		QSqlQuery query;
		if (!ExecuteQuery(R"(SELECT 1 FROM "Parameters" WHERE "Id" = :Id)", {{QStringLiteral(":Id"), QString::fromUtf8(info.setId)}}, problems, &query)){
			return false;
		}

		isFound = isFound || query.next();
	}

	return true;
}


bool CParamsSetStore::CheckForChanges(bool& isChanged, QStringList& problems) const
{
	qint64 dataVersion = -1;
	if (!ReadDataVersion(dataVersion, problems)){
		return false;
	}

	isChanged = dataVersion != m_dataVersion;

	return true;
}


bool CParamsSetStore::Load(QStringList& problems)
{
	// The transaction gives one state of the database for all queries
	if (!m_databaseEngine.BeginTransaction()){
		problems << QStringLiteral("The transaction of the parameter database cannot be started");

		return false;
	}

	Content content;
	qint64 dataVersion = -1;
	const bool isContentRead = ReadContent(content, problems) && ReadDataVersion(dataVersion, problems);

	// Nothing was written
	m_databaseEngine.CancelTransaction();

	if (!isContentRead){
		return false;
	}

	m_dataVersion = dataVersion;

	Nodes nodes = CreateNodes(problems);
	FindRows(nodes, content.links, true);

	std::vector<std::unique_ptr<istd::CChangeGroup>> changeGroups;

	m_knownValues.clear();

	for (const Node& node : nodes){
		const Rows::const_iterator rowIter = content.rows.constFind(node.rowId);
		if ((node.typePtr == nullptr) || (rowIter == content.rows.constEnd())){
			continue;
		}

		QJsonObject currentValue;
		if (!node.typePtr->GetValue(*node.paramPtr, currentValue)){
			continue;
		}

		QJsonObject value;
		bool isMigrated = false;
		QString errorMessage;
		bool isRead = ReadValue(node, *rowIter, value, isMigrated, errorMessage);
		if (isRead && (value != currentValue)){
			if (changeGroups.empty()){
				for (const ParamsSetInfo& info : std::as_const(m_paramsSets)){
					changeGroups.push_back(std::make_unique<istd::CChangeGroup>(info.paramsSetPtr));
				}
			}

			isRead = node.typePtr->SetValue(*node.paramPtr, value, errorMessage);
		}

		if (!isRead){
			problems << GetProblem(node.path, QStringLiteral("the stored value is not used: %1").arg(errorMessage));

			// The row is not written until the parameter gets another value than the one it has now
			m_knownValues.insert(node.rowId, currentValue);
		}
		else if (!isMigrated && node.typePtr->GetValue(*node.paramPtr, currentValue)){
			// The value of the parameter, not the one of the row: the parameter may have adapted it, e.g. to its limits
			m_knownValues.insert(node.rowId, currentValue);
		}
	}

	return true;
}


bool CParamsSetStore::Save(QStringList& problems)
{
	if (!m_databaseEngine.BeginTransaction()){
		problems << QStringLiteral("The transaction of the parameter database cannot be started");

		return false;
	}

	// A statement that can write takes the lock for writing now: what is read next cannot be changed by another program before it is written
	bool isWritten = ExecuteQuery(R"(UPDATE "Parameters" SET "TypeVersion" = "TypeVersion" WHERE FALSE)", QVariantMap(), problems);

	Content content;
	isWritten = isWritten && ReadContent(content, problems);

	QHash<QByteArray, QJsonObject> writtenValues = m_knownValues;
	if (isWritten){
		Nodes nodes = CreateNodes(problems);
		FindRows(nodes, content.links, false);

		isWritten = WriteNodes(nodes, content, writtenValues, problems);
	}

	if (isWritten && !m_databaseEngine.FinishTransaction()){
		problems << QStringLiteral("The transaction of the parameter database cannot be finished");

		isWritten = false;
	}

	if (!isWritten){
		m_databaseEngine.CancelTransaction();

		return false;
	}

	m_knownValues = writtenValues;

	return true;
}


// private methods

CParamsSetStore::Nodes CParamsSetStore::CreateNodes(QStringList& problems) const
{
	Nodes nodes;
	NodeIndices indices;

	// The sets of the store go first: one of them that is also a parameter of another one is only used there
	for (const ParamsSetInfo& info : m_paramsSets){
		Node node;
		node.isRoot = true;
		node.path = QString::fromUtf8(info.setId);
		node.paramPtr = info.paramsSetPtr;
		node.paramsSetPtr = info.paramsSetPtr;
		node.rowId = info.setId;

		indices.insert(GetIdentity(*info.paramsSetPtr), int(nodes.size()));
		nodes.push_back(node);
	}

	for (int index = 0; index < m_paramsSets.size(); ++index){
		AddParameters(index, nodes, indices, problems);
	}

	return nodes;
}


void CParamsSetStore::AddParameters(int setIndex, Nodes& nodes, NodeIndices& indices, QStringList& problems) const
{
	iprm::IParamsSet& paramsSet = *nodes[size_t(setIndex)].paramsSetPtr;
	const QString setPath = nodes[size_t(setIndex)].path;

	// Only the parameters of the set itself: the ones that cannot be edited belong to another set, that gives them as defaults
	const iprm::IParamsSet::Ids editableIds = paramsSet.GetParamIds(true);
	QByteArrayList parameterIds(editableIds.constBegin(), editableIds.constEnd());
	std::sort(parameterIds.begin(), parameterIds.end());

	for (const QByteArray& parameterId : std::as_const(parameterIds)){
		// The parameters of a set in the set are reached through it
		if (parameterId.contains('/')){
			continue;
		}

		iser::ISerializable* paramPtr = paramsSet.GetEditableParameter(parameterId);
		if (paramPtr == nullptr){
			continue;
		}

		const Place place = {setIndex, parameterId};

		const NodeIndices::const_iterator indexIter = indices.constFind(GetIdentity(*paramPtr));
		if (indexIter != indices.constEnd()){
			nodes[size_t(*indexIter)].places << place;
			continue;
		}

		Node node;
		node.path = QStringLiteral("%1/%2").arg(setPath, QString::fromUtf8(parameterId));
		node.paramPtr = paramPtr;
		node.places << place;

		const bool isSecret =
					(dynamic_cast<const imtcrypt::ISecretParam*>(paramPtr) != nullptr) ||
					(dynamic_cast<const imtcrypt::ISecretTextParam*>(paramPtr) != nullptr);
		if (isSecret){
			QJsonObject content;
			const bool isInStore = GetSerializedContent(*paramPtr, content) && std::all_of(content.constBegin(), content.constEnd(), [](const QJsonValue& value){
				return value.toString().isEmpty();
			});
			if (!isInStore){
				problems << GetProblem(node.path, QStringLiteral("the secret is not in a secret store and is not stored"));
			}

			continue;
		}

		node.typePtr = FindType(*paramPtr);
		if (node.typePtr != nullptr){
			// A parameter that never gets to a settings file has a value of the running program only
			QJsonObject content;
			if (GetSerializedContent(*paramPtr, content) && content.isEmpty()){
				continue;
			}

			const QString lostContent = node.typePtr->GetLostContent(*paramPtr);
			if (!lostContent.isEmpty()){
				problems << GetProblem(node.path, lostContent);
			}
		}
		else{
			// A set with a selection gives the parameters of another set after each selection
			node.paramsSetPtr = dynamic_cast<iprm::IParamsSet*>(paramPtr);
			if ((node.paramsSetPtr == nullptr) || (dynamic_cast<const iprm::ISelectionParam*>(paramPtr) != nullptr)){
				problems << GetProblem(node.path, QStringLiteral("the parameter is not stored, there is no type for it"));
				continue;
			}
		}

		const int nodeIndex = int(nodes.size());
		indices.insert(GetIdentity(*paramPtr), nodeIndex);
		nodes.push_back(node);

		if (node.paramsSetPtr != nullptr){
			AddParameters(nodeIndex, nodes, indices, problems);
		}
	}
}


const IStoredParamType* CParamsSetStore::FindType(const iser::ISerializable& param) const
{
	for (const StoredParamTypePtr& typePtr : m_types){
		if (typePtr->IsParamSupported(param)){
			return typePtr.get();
		}
	}

	return nullptr;
}


const IStoredParamType* CParamsSetStore::FindType(const QByteArray& typeId) const
{
	for (const StoredParamTypePtr& typePtr : m_types){
		if (typePtr->GetTypeId() == typeId){
			return typePtr.get();
		}
	}

	return nullptr;
}


bool CParamsSetStore::ReadContent(Content& content, QStringList& problems) const
{
	// UNION leaves out the rows that are already found, so it ends also if a set contains itself
	static const QByteArray tree = R"(
		WITH RECURSIVE "Tree"("Id") AS (
			SELECT "Id" FROM "Parameters" WHERE "Id" = :SetId
			UNION
			SELECT "ParameterLinks"."ChildId" FROM "ParameterLinks" INNER JOIN "Tree" ON "ParameterLinks"."ParentId" = "Tree"."Id"
		)
	)";

	for (const ParamsSetInfo& info : m_paramsSets){
		const QVariantMap bindValues = {{QStringLiteral(":SetId"), QString::fromUtf8(info.setId)}};

		QSqlQuery rowQuery;
		if (!ExecuteQuery(
					tree + R"(SELECT "Id", "TypeId", "TypeVersion", "Value" FROM "Parameters" WHERE "Id" IN (SELECT "Id" FROM "Tree"))",
					bindValues,
					problems,
					&rowQuery)){
			return false;
		}

		while (rowQuery.next()){
			Row row;
			row.typeId = rowQuery.value(1).toString().toUtf8();
			row.version = rowQuery.value(2).toInt();
			row.value = rowQuery.value(3).toString().toUtf8();

			content.rows.insert(rowQuery.value(0).toString().toUtf8(), row);
		}

		QSqlQuery linkQuery;
		if (!ExecuteQuery(
					tree + R"(SELECT "ParentId", "ParameterId", "ChildId", "Kind" FROM "ParameterLinks" WHERE "ParentId" IN (SELECT "Id" FROM "Tree"))",
					bindValues,
					problems,
					&linkQuery)){
			return false;
		}

		while (linkQuery.next()){
			Link link;
			link.childId = linkQuery.value(2).toString().toUtf8();
			link.isOwner = linkQuery.value(3).toString() == QLatin1StringView("Composition");

			content.links.insert(LinkId(linkQuery.value(0).toString().toUtf8(), linkQuery.value(1).toString().toUtf8()), link);
		}
	}

	return true;
}


bool CParamsSetStore::ReadDataVersion(qint64& dataVersion, QStringList& problems) const
{
	QSqlQuery query;
	if (!ExecuteQuery("PRAGMA data_version", QVariantMap(), problems, &query) || !query.next()){
		return false;
	}

	dataVersion = query.value(0).toLongLong();

	return true;
}


bool CParamsSetStore::ReadValue(const Node& node, const Row& row, QJsonObject& value, bool& isMigrated, QString& errorMessage) const
{
	isMigrated = false;

	const QJsonDocument document = QJsonDocument::fromJson(row.value);
	if (!document.isObject()){
		errorMessage = QStringLiteral("it is not a JSON object");

		return false;
	}

	value = document.object();

	QByteArray typeId = row.typeId;
	int version = row.version;

	for (int step = 0; step < s_maxMigrationSteps; ++step){
		// Each version is checked against its own schema, so a step gets only data that it was made for
		const IStoredParamType* typePtr = FindType(typeId);
		const imtbase::CJsonSchema* schemaPtr = (typePtr != nullptr) ? typePtr->GetSchema(version) : nullptr;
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

		if ((typeId == node.typePtr->GetTypeId()) && (version == node.typePtr->GetVersion())){
			return true;
		}

		if (!node.typePtr->MigrateValue(typeId, version, value)){
			errorMessage = QStringLiteral("there is no migration from version %1 of the type '%2' to version %3 of the type '%4'")
						.arg(version)
						.arg(QString::fromUtf8(typeId))
						.arg(node.typePtr->GetVersion())
						.arg(QString::fromUtf8(node.typePtr->GetTypeId()));

			return false;
		}

		isMigrated = true;
	}

	errorMessage = QStringLiteral("the migration does not end");

	return false;
}


void CParamsSetStore::FindRows(Nodes& nodes, const Links& links, bool isRowShared) const
{
	QSet<QByteArray> usedRowIds;
	for (const Node& node : nodes){
		if (!node.rowId.isEmpty()){
			usedRowIds.insert(node.rowId);
		}
	}

	// A parameter takes the row that its owner had for it; only then the rows that are used by other sets are taken
	for (const bool isOwnerRequired : {true, false}){
		for (Node& node : nodes){
			if (!node.rowId.isEmpty()){
				continue;
			}

			const QSet<QByteArray> excludedRowIds = isRowShared ? QSet<QByteArray>() : usedRowIds;

			node.rowId = FindRow(nodes, node, links, isOwnerRequired, excludedRowIds);
			if (node.rowId.isEmpty()){
				const QByteArray formerRowId = FindFormerRow(node, links);
				if (!excludedRowIds.contains(formerRowId)){
					node.rowId = formerRowId;
				}
			}

			if (!node.rowId.isEmpty()){
				usedRowIds.insert(node.rowId);
			}
		}
	}
}


QByteArray CParamsSetStore::FindRow(
			const Nodes& nodes,
			const Node& node,
			const Links& links,
			bool isOwnerRequired,
			const QSet<QByteArray>& excludedRowIds)
{
	for (const Place& place : node.places){
		const Links::const_iterator linkIter = links.constFind(LinkId(nodes[size_t(place.parentIndex)].rowId, place.parameterId));
		if (		(linkIter != links.constEnd()) &&
					(linkIter->isOwner || !isOwnerRequired) &&
					!excludedRowIds.contains(linkIter->childId)){
			return linkIter->childId;
		}
	}

	return QByteArray();
}


QByteArray CParamsSetStore::FindFormerRow(const Node& node, const Links& links) const
{
	const QStringList formerIds = m_formerPaths.value(node.path).split('/', Qt::SkipEmptyParts);
	if (formerIds.size() < 2){
		return QByteArray();
	}

	QByteArray rowId = formerIds.first().toUtf8();
	for (int index = 1; index < formerIds.size(); ++index){
		rowId = links.value(LinkId(rowId, formerIds[index].toUtf8())).childId;
	}

	return rowId;
}


bool CParamsSetStore::WriteNodes(
			Nodes& nodes,
			const Content& content,
			QHash<QByteArray, QJsonObject>& writtenValues,
			QStringList& problems) const
{
	for (Node& node : nodes){
		if (!WriteValue(node, content, writtenValues, problems)){
			return false;
		}
	}

	if (!WriteLinks(nodes, content, problems)){
		return false;
	}

	// The parameters that got another place have their new owners now, the other ones go with the set
	for (const Node& node : nodes){
		if (node.isFormerSet && !RemoveChildren(node.rowId, problems)){
			return false;
		}
	}

	return true;
}


bool CParamsSetStore::WriteValue(
			Node& node,
			const Content& content,
			QHash<QByteArray, QJsonObject>& writtenValues,
			QStringList& problems) const
{
	const Rows::const_iterator rowIter = content.rows.constFind(node.rowId);
	const bool isNew = rowIter == content.rows.constEnd();

	QByteArray typeId = s_setTypeId;
	int version = s_setVersion;
	QVariant storedValue;

	if (node.typePtr != nullptr){
		QJsonObject value;
		if (!node.typePtr->GetValue(*node.paramPtr, value)){
			problems << GetProblem(node.path, QStringLiteral("the value cannot be read from the parameter"));

			return true;
		}

		const QHash<QByteArray, QJsonObject>::const_iterator knownIter = writtenValues.constFind(node.rowId);
		if (!isNew && (knownIter != writtenValues.constEnd()) && (*knownIter == value)){
			return true;
		}

		typeId = node.typePtr->GetTypeId();
		version = node.typePtr->GetVersion();

		const imtbase::CJsonSchema* schemaPtr = node.typePtr->GetSchema(version);
		QString errorMessage;
		if ((schemaPtr == nullptr) || !schemaPtr->Check(value, errorMessage)){
			problems << GetProblem(node.path, QStringLiteral("the value is not stored, it does not match the schema of version %1 of the type '%2': %3")
						.arg(version)
						.arg(QString::fromUtf8(typeId), errorMessage));

			return true;
		}

		if (isNew){
			node.rowId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
		}

		writtenValues.insert(node.rowId, value);
		storedValue = QString::fromUtf8(QJsonDocument(value).toJson(QJsonDocument::Compact));

		node.isFormerSet = !isNew && (rowIter->typeId == s_setTypeId);
	}
	else if (!isNew && (rowIter->typeId == s_setTypeId)){
		return true;
	}
	else if (node.rowId.isEmpty()){
		node.rowId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	}

	return ExecuteQuery(R"(
				INSERT INTO "Parameters"("Id", "TypeId", "TypeVersion", "Value") VALUES(:Id, :TypeId, :TypeVersion, :Value)
				ON CONFLICT("Id") DO UPDATE SET
					"TypeId" = excluded."TypeId",
					"TypeVersion" = excluded."TypeVersion",
					"Value" = excluded."Value",
					"LastModified" = CURRENT_TIMESTAMP
			)",
			{
				{QStringLiteral(":Id"), QString::fromUtf8(node.rowId)},
				{QStringLiteral(":TypeId"), QString::fromUtf8(typeId)},
				{QStringLiteral(":TypeVersion"), version},
				{QStringLiteral(":Value"), storedValue}},
			problems);
}


bool CParamsSetStore::WriteLinks(const Nodes& nodes, const Content& content, QStringList& problems) const
{
	// A row has one owner: before it gets a new one, the old one becomes a user of it
	for (const Node& node : nodes){
		if (node.isRoot || node.places.isEmpty() || node.rowId.isEmpty() || !content.rows.contains(node.rowId)){
			continue;
		}

		const Place& ownerPlace = node.places.first();
		const LinkId ownerId(nodes[size_t(ownerPlace.parentIndex)].rowId, ownerPlace.parameterId);
		const Links::const_iterator linkIter = content.links.constFind(ownerId);
		if ((linkIter != content.links.constEnd()) && linkIter->isOwner && (linkIter->childId == node.rowId)){
			continue;
		}

		if (!ExecuteQuery(
					R"(UPDATE "ParameterLinks" SET "Kind" = 'Aggregation' WHERE "ChildId" = :ChildId AND "Kind" = 'Composition')",
					{{QStringLiteral(":ChildId"), QString::fromUtf8(node.rowId)}},
					problems)){
			return false;
		}
	}

	QSet<QByteArray> replacedRowIds;

	// The links to the owners are written after the ones to the users: a link that was the owner of another row is free then
	for (const bool isOwner : {false, true}){
		for (const Node& node : nodes){
			if (node.rowId.isEmpty()){
				continue;
			}

			for (int index = 0; index < node.places.size(); ++index){
				if (((index == 0) && !node.isRoot) != isOwner){
					continue;
				}

				const Place& place = node.places[index];
				const LinkId linkId(nodes[size_t(place.parentIndex)].rowId, place.parameterId);
				const Links::const_iterator linkIter = content.links.constFind(linkId);
				if ((linkIter != content.links.constEnd()) && (linkIter->childId == node.rowId) && (linkIter->isOwner == isOwner)){
					continue;
				}

				// What a set only used is not removed with its link
				if ((linkIter != content.links.constEnd()) && linkIter->isOwner && (linkIter->childId != node.rowId)){
					replacedRowIds.insert(linkIter->childId);
				}

				if (!ExecuteQuery(R"(
							INSERT INTO "ParameterLinks"("ParentId", "ParameterId", "ChildId", "Kind") VALUES(:ParentId, :ParameterId, :ChildId, :Kind)
							ON CONFLICT("ParentId", "ParameterId") DO UPDATE SET "ChildId" = excluded."ChildId", "Kind" = excluded."Kind"
						)",
						{
							{QStringLiteral(":ParentId"), QString::fromUtf8(linkId.first)},
							{QStringLiteral(":ParameterId"), QString::fromUtf8(linkId.second)},
							{QStringLiteral(":ChildId"), QString::fromUtf8(node.rowId)},
							{QStringLiteral(":Kind"), isOwner ? QStringLiteral("Composition") : QStringLiteral("Aggregation")}},
						problems)){
					return false;
				}
			}
		}
	}

	for (const QByteArray& rowId : std::as_const(replacedRowIds)){
		if (!RemoveUnusedRow(rowId, problems)){
			return false;
		}
	}

	return true;
}


bool CParamsSetStore::RemoveUnusedRow(const QByteArray& rowId, QStringList& problems) const
{
	const QVariantMap bindValues = {{QStringLiteral(":Id"), QString::fromUtf8(rowId)}};

	QSqlQuery query;
	if (!ExecuteQuery(R"(SELECT 1 FROM "ParameterLinks" WHERE "ChildId" = :Id)", bindValues, problems, &query)){
		return false;
	}

	if (query.next()){
		return true;
	}

	return RemoveChildren(rowId, problems) && ExecuteQuery(R"(DELETE FROM "Parameters" WHERE "Id" = :Id)", bindValues, problems);
}


bool CParamsSetStore::RemoveChildren(const QByteArray& rowId, QStringList& problems) const
{
	const QVariantMap bindValues = {{QStringLiteral(":Id"), QString::fromUtf8(rowId)}};

	QByteArrayList ownedRowIds;
	{
		QSqlQuery query;
		if (!ExecuteQuery(
					R"(SELECT "ChildId" FROM "ParameterLinks" WHERE "ParentId" = :Id AND "Kind" = 'Composition')",
					bindValues,
					problems,
					&query)){
			return false;
		}

		while (query.next()){
			ownedRowIds << query.value(0).toString().toUtf8();
		}
	}

	if (!ExecuteQuery(R"(DELETE FROM "ParameterLinks" WHERE "ParentId" = :Id)", bindValues, problems)){
		return false;
	}

	for (const QByteArray& ownedRowId : std::as_const(ownedRowIds)){
		if (!RemoveUnusedRow(ownedRowId, problems)){
			return false;
		}
	}

	return true;
}


bool CParamsSetStore::ExecuteQuery(
			const QByteArray& query,
			const QVariantMap& bindValues,
			QStringList& problems,
			QSqlQuery* resultPtr) const
{
	QSqlError error;
	QSqlQuery result = bindValues.isEmpty() ?
				m_databaseEngine.ExecSqlQuery(query, &error) :
				m_databaseEngine.ExecSqlQuery(query, bindValues, &error);
	if ((error.type() != QSqlError::NoError) || !result.isActive()){
		problems << QStringLiteral("The parameter database cannot be used: %1").arg(error.text());

		return false;
	}

	if (resultPtr != nullptr){
		*resultPtr = std::move(result);
	}

	return true;
}


} // namespace imtdb


