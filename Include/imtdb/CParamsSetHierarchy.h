// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <vector>

// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QHash>
#include <QtCore/QList>
#include <QtCore/QStringList>

// ACF includes
#include <iprm/IParamsSet.h>

// ImtCore includes
#include <imtdb/StandardParamTypes.h>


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
	};

	struct Node
	{
		/// Path of the first place, e.g. "/Mail/Port". The set itself is "/"
		QString path;

		/// The first place is the owner. The set itself has places only if it is a parameter of a set in it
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
	CParamsSetHierarchy(iprm::IParamsSet& paramsSet, const StoredParamTypes& types);

	const Nodes& GetNodes() const;

	/**
		Tell whether a place of a node owns it.
	*/
	static bool IsOwner(int nodeIndex, int placeIndex);

	/**
		What is lost because it is not stored, one text for each parameter, with its path and without its value.
	*/
	const QStringList& GetProblems() const;

private:
	void AddParameters(int setIndex, iprm::IParamsSet& paramsSet, const StoredParamTypes& types);

private:
	Nodes m_nodes;
	QStringList m_problems;

	/// Two parameters are the same one if they are the same object, whatever interface they were given with
	QHash<const void*, int> m_nodeIndices;
};


} // namespace imtdb


