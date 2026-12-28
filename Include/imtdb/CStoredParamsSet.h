// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QHash>
#include <QtCore/QMap>
#include <QtCore/QPair>
#include <QtCore/QStringList>

// ImtCore includes
#include <imtdb/CParamsSetHierarchy.h>
#include <imtdb/CStoredParamValue.h>


namespace imtdb
{


/**
	A parameter set as it is stored: the values of the parameters and the links of the sets to them.

	A value has the path of the parameter in the set that owns it. A parameter of the program is found by the links of the sets that have
	it, not by its path, so it finds its value also if another set owns it now.
*/
class CStoredParamsSet
{
public:
	/// Values by their paths
	typedef QMap<QString, CStoredParamValue> Values;

	struct Link
	{
		QString childPath;

		/// Composition if \c true, otherwise aggregation
		bool isOwner = false;
	};

	/// Path of the set and ID of the parameter in it
	typedef QPair<QString, QByteArray> PlaceId;
	typedef QMap<PlaceId, Link> Links;

	/// Former paths of the parameters that got another ID or another set, by their present paths
	typedef QHash<QString, QString> FormerPaths;

	const Values& GetValues() const;
	const Links& GetLinks() const;

	void AddValue(const QString& path, const CStoredParamValue& value);
	void AddLink(const PlaceId& placeId, const Link& link);

	/**
		Take the values of all parameters. A value that does not match its schema is left out.
		\param problems	Reasons for the values that are left out, with the path and without the value.
	*/
	void ReadFromHierarchy(const CParamsSetHierarchy& hierarchy, QStringList& problems);

	/**
		Set the values of the parameters. A parameter without a stored value is not changed. The observers of the set get one
		notification, and only if a parameter is changed.
		\param problems	Reasons for the values that cannot be used, with the path and without the value.
	*/
	void WriteToHierarchy(
				const CParamsSetHierarchy& hierarchy,
				const CStoredParamTypes& types,
				const FormerPaths& formerPaths,
				QStringList& problems) const;

private:
	/**
		Find the values of the parameters.
		\return	Paths of the values in the order of the nodes, empty for a parameter without a value.
	*/
	QStringList FindPaths(const CParamsSetHierarchy::Nodes& nodes, const FormerPaths& formerPaths) const;

	/**
		Find the value of a parameter by the links of its places.
		\param setPaths	Paths of the sets in the order of the nodes.
	*/
	QString FindLinkedPath(const CParamsSetHierarchy::Node& node, const QStringList& setPaths, bool isOwnerRequired) const;

	/**
		Find the value that a parameter had at its former place.
	*/
	QString FindFormerPath(const QString& formerPath) const;

private:
	Values m_values;
	Links m_links;
};


} // namespace imtdb


