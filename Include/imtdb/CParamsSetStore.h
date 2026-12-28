// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <vector>

// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QHash>
#include <QtCore/QJsonObject>
#include <QtCore/QList>
#include <QtCore/QSet>
#include <QtCore/QStringList>
#include <QtSql/QSqlQuery>

// ACF includes
#include <iprm/IParamsSet.h>

// ImtCore includes
#include <imtdb/StandardParamTypes.h>


namespace imtdb
{


class IDatabaseEngine;


/**
	Stores parameter sets in a SQLite database: every parameter in a row of its own, with its type and the version of the type.

	\par Values
	A parameter is a JSON value of its type (IStoredParamType), checked against the schema of the type when it is read and written.
	A value of an older version is migrated when it is read. A value that cannot be used (its schema is broken, it was written by a newer
	program, an option does not exist any more) concerns only this parameter: the parameter keeps the value that it has, usually its
	default, and the row is left as it is until the parameter is changed.

	\par Changes of a parameter set
	A parameter that is new in the program has no row yet: it keeps its default and gets a row with the next Save(). The rows of parameters
	that the program does not have any more stay, so an older program finds its values again.
	A parameter that got another ID or was moved to another set finds its row with SetMovedParameters().

	\par Hierarchy
	A set contains a parameter either by composition or by aggregation (table ParameterLinks). The kind is not configured, it follows from
	the objects: a parameter object that is found in several sets is one row. The first set that has it owns it (composition), the other
	ones use it (aggregation). The sets are searched in the order of the call, the parameters of a set in the order of their IDs.
	- A row has one owner at most. If an owned parameter is replaced by another one, its row is removed with everything it owns, except
	  what is still used by another set.
	- If a shared parameter becomes two parameters, both start with the shared value, and get their own rows with the next Save().
	- If two parameters become a shared one, it takes the value of the first one.

	\par Several programs
	Save() writes only the parameters that were changed since they were read or written by this object. So two programs with the same
	database do not overwrite the changes of each other, unless they change the same parameter.

	\par Secrets
	A secret (imtcrypt::ISecretParam, imtcrypt::ISecretTextParam) is never stored here, it belongs to its secret store. A secret that is
	not in a store is reported.
	A parameter that does not serialize anything (e.g. a text parameter with \c SerializeParams off) is not stored either.

	The functions report the problems of single parameters in the list \c problems, one text for each, with the path of the parameter and
	without its value. They must be called from one thread, the one that changes the parameters, and not inside a transaction of the engine.
*/
class CParamsSetStore
{
public:
	struct ParamsSetInfo
	{
		/// ID of the set in the database. It never changes.
		QByteArray setId;
		iprm::IParamsSet* paramsSetPtr = nullptr;
	};
	typedef QList<ParamsSetInfo> ParamsSetInfos;

	/**
		\param databaseEngine	Engine of a SQLite database.
		\param paramsSets		All sets that share parameters. Their IDs are not empty and different.
		\param additionalTypes	Types that are used before the standard ones (see CreateStandardParamTypes()).
	*/
	CParamsSetStore(
				const IDatabaseEngine& databaseEngine,
				const ParamsSetInfos& paramsSets,
				const StoredParamTypes& additionalTypes = StoredParamTypes());

	/**
		Set the former places of parameters. They are used for a parameter that has no row at its present place.
		\param formerPaths	Path of the present place -> path of the former one. A path has the ID of a set of the store and the IDs of the
							parameters, separated by '/', e.g. "Settings/Mail/Port". If a set is moved, its parameters move with it.
	*/
	void SetMovedParameters(const QHash<QString, QString>& formerPaths);

	/**
		Create the tables if they do not exist.
	*/
	bool EnsureTables(QStringList& problems) const;

	/**
		Tell whether one of the sets is in the database.
		\return	\c false if the database cannot be read.
	*/
	bool FindParamsSets(bool& isFound, QStringList& problems) const;

	/**
		Tell whether another program has changed the database since the last Load().
		\return	\c false if the database cannot be read.
	*/
	bool CheckForChanges(bool& isChanged, QStringList& problems) const;

	/**
		Read the parameters. The observers of a set get one notification, and only if one of its parameters is changed by it.
		\return	\c false if the database cannot be read; the parameters are not changed then. A problem of a single parameter is not a failure.
	*/
	bool Load(QStringList& problems);

	/**
		Write the parameters that are changed since they were read or written, in one transaction.
		\return	\c false if nothing could be written. A problem of a single parameter is not a failure.
	*/
	bool Save(QStringList& problems);

private:
	/// Place of a parameter in a set: the index of the set in the nodes and the ID of the parameter in it
	struct Place
	{
		int parentIndex = -1;
		QByteArray parameterId;
	};

	/// A parameter object of the program. The first place is its owner, except for a set of the store: it is only used by other sets
	struct Node
	{
		QString path;
		bool isRoot = false;
		iser::ISerializable* paramPtr = nullptr;
		iprm::IParamsSet* paramsSetPtr = nullptr;
		const IStoredParamType* typePtr = nullptr;
		QList<Place> places;
		QByteArray rowId;

		/// The row had a set, that has a value now
		bool isFormerSet = false;
	};
	typedef std::vector<Node> Nodes;
	typedef QHash<const void*, int> NodeIndices;

	struct Row
	{
		QByteArray typeId;
		int version = 0;
		QByteArray value;
	};
	typedef QHash<QByteArray, Row> Rows;

	struct Link
	{
		QByteArray childId;
		bool isOwner = false;
	};
	typedef QPair<QByteArray, QByteArray> LinkId;
	typedef QHash<LinkId, Link> Links;

	/// What the database has of the sets
	struct Content
	{
		Rows rows;
		Links links;
	};

	Nodes CreateNodes(QStringList& problems) const;
	void AddParameters(int setIndex, Nodes& nodes, NodeIndices& indices, QStringList& problems) const;
	const IStoredParamType* FindType(const iser::ISerializable& param) const;
	const IStoredParamType* FindType(const QByteArray& typeId) const;

	bool ReadContent(Content& content, QStringList& problems) const;
	bool ReadDataVersion(qint64& dataVersion, QStringList& problems) const;
	bool ReadValue(const Node& node, const Row& row, QJsonObject& value, bool& isMigrated, QString& errorMessage) const;
	void FindRows(Nodes& nodes, const Links& links, bool isRowShared) const;
	static QByteArray FindRow(const Nodes& nodes, const Node& node, const Links& links, bool isOwnerRequired, const QSet<QByteArray>& excludedRowIds);
	QByteArray FindFormerRow(const Node& node, const Links& links) const;

	bool WriteNodes(Nodes& nodes, const Content& content, QHash<QByteArray, QJsonObject>& writtenValues, QStringList& problems) const;
	bool WriteValue(Node& node, const Content& content, QHash<QByteArray, QJsonObject>& writtenValues, QStringList& problems) const;
	bool WriteLinks(const Nodes& nodes, const Content& content, QStringList& problems) const;
	bool RemoveUnusedRow(const QByteArray& rowId, QStringList& problems) const;
	bool RemoveChildren(const QByteArray& rowId, QStringList& problems) const;

	bool ExecuteQuery(const QByteArray& query, const QVariantMap& bindValues, QStringList& problems, QSqlQuery* resultPtr = nullptr) const;

private:
	const IDatabaseEngine& m_databaseEngine;
	ParamsSetInfos m_paramsSets;
	StoredParamTypes m_types;
	QHash<QString, QString> m_formerPaths;

	/// Changed by SQLite with every change of another connection
	qint64 m_dataVersion;

	/// The values of the rows as the program knows them, by the ID of the row
	QHash<QByteArray, QJsonObject> m_knownValues;
};


} // namespace imtdb


