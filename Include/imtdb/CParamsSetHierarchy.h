// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <vector>

// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QHash>
#include <QtCore/QJsonObject>
#include <QtCore/QList>
#include <QtCore/QStringList>

// ACF includes
#include <iprm/IParamsSet.h>

// ImtCore includes
#include <imtdb/CStoredParamTypes.h>


namespace imtdb
{


/**
	The parameters of a set and of all sets in it, as they are stored: every parameter object once, with all its places.

	A set contains a parameter either by composition or by aggregation. This is not configured, it follows from the objects: the first
	place where an object is found owns it (composition), a set that has the same object at another place only uses it (aggregation).
	The parameters of a set are searched in the order of their IDs, a set in it with everything it has before the next one.

	Not a part of the hierarchy, because they are never stored:
	- a secret (imtcrypt::ISecretParam, imtcrypt::ISecretTextParam), it belongs to its secret store,
	- a parameter that does not serialize anything, e.g. a text parameter with \c SerializeParams off,
	- a parameter without a type.
*/
class CParamsSetHierarchy
{
public:
	struct Place
	{
		/// Index of the node of the set
		int parentIndex = -1;
		QByteArray parameterId;

		/// Composition if \c true, otherwise aggregation
		bool isOwner = false;
	};

	struct Node
	{
		/// Path of the first place, e.g. "/Mail/Port". The set itself is "/"
		QString path;

		/// The set itself has places only if it is a parameter of a set in it, they do not own it
		QList<Place> places;

		iser::ISerializable* paramPtr = nullptr;

		/// Type of the value, \c nullptr for a set
		const IStoredParamType* typePtr = nullptr;
	};

	/// The set itself is the first node, a parameter follows the set that owns it
	typedef std::vector<Node> Nodes;

	/**
		\param types	Possible types of the parameters, the first one that supports a parameter is used. They must exist as long as the nodes.
	*/
	CParamsSetHierarchy(iprm::IParamsSet& paramsSet, const CStoredParamTypes& types);

	const Nodes& GetNodes() const;

	/**
		What is lost because it is not stored, one text for each parameter, with its path and without its value.
	*/
	const QStringList& GetProblems() const;

private:
	/**
		Add the parameters of a set.
		\param setIndex	Index of the node of the set.
	*/
	void AddParameters(int setIndex, iprm::IParamsSet& paramsSet, const CStoredParamTypes& types);

	/**
		Tell whether a parameter is stored. What is lost because it is not stored is added to the problems.
	*/
	bool IsStored(const Node& node);

	/**
		Get what a parameter would write to a settings file. Some parameters are not made to be stored and write nothing, a secret in a
		secret store writes an empty value.
		\return	\c false if the parameter cannot be serialized.
	*/
	static bool GetSerializedContent(iser::ISerializable& param, QJsonObject& content);
	static bool IsSecret(const iser::ISerializable& param);
	static bool IsSecretInStore(iser::ISerializable& param);

	/**
		Get the parameter as a set with parameters of its own. A set with a selection is not one of them: it gives the parameters of another
		set after each selection.
	*/
	static iprm::IParamsSet* GetParamsSet(iser::ISerializable& param);

private:
	Nodes m_nodes;
	QStringList m_problems;

	/// Two parameters are the same one if they are the same object, whatever interface they were given with
	QHash<const void*, int> m_nodeIndices;
};


} // namespace imtdb


