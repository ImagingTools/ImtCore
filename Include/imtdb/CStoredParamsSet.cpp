// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdb/CStoredParamsSet.h>


// STL includes
#include <memory>

// ACF includes
#include <istd/CChangeGroup.h>


namespace imtdb
{


// public methods

const CStoredParamsSet::Values& CStoredParamsSet::GetValues() const
{
	return m_values;
}


const CStoredParamsSet::Links& CStoredParamsSet::GetLinks() const
{
	return m_links;
}


void CStoredParamsSet::AddValue(const QString& path, const CStoredParamValue& value)
{
	m_values.insert(path, value);
}


void CStoredParamsSet::AddLink(const PlaceId& placeId, const Link& link)
{
	m_links.insert(placeId, link);
}


void CStoredParamsSet::ReadFromHierarchy(const CParamsSetHierarchy& hierarchy, QStringList& problems)
{
	m_values.clear();
	m_links.clear();

	const CParamsSetHierarchy::Nodes& nodes = hierarchy.GetNodes();
	for (const CParamsSetHierarchy::Node& node : nodes){
		CStoredParamValue value;
		QString errorMessage;
		if ((node.typePtr != nullptr) && !value.ReadFromParam(*node.paramPtr, *node.typePtr, errorMessage)){
			problems << QStringLiteral("%1: the value is not stored: %2").arg(node.path, errorMessage);

			continue;
		}

		AddValue(node.path, value);

		for (const CParamsSetHierarchy::Place& place : node.places){
			AddLink(PlaceId(nodes[size_t(place.parentIndex)].path, place.parameterId), {node.path, place.isOwner});
		}
	}
}


void CStoredParamsSet::WriteToHierarchy(
			const CParamsSetHierarchy& hierarchy,
			const CStoredParamTypes& types,
			const FormerPaths& formerPaths,
			QStringList& problems) const
{
	const CParamsSetHierarchy::Nodes& nodes = hierarchy.GetNodes();
	const QStringList paths = FindPaths(nodes, formerPaths);

	std::unique_ptr<istd::CChangeGroup> changeGroupPtr;

	for (size_t nodeIndex = 0; nodeIndex < nodes.size(); ++nodeIndex){
		const CParamsSetHierarchy::Node& node = nodes[nodeIndex];
		const Values::const_iterator valueIter = m_values.constFind(paths[qsizetype(nodeIndex)]);
		if ((node.typePtr == nullptr) || (valueIter == m_values.constEnd())){
			continue;
		}

		CStoredParamValue value = *valueIter;
		QString errorMessage;
		bool isValueUsed = value.ConvertToType(*node.typePtr, types, errorMessage);
		if (isValueUsed && !value.IsValueOfParam(*node.paramPtr, *node.typePtr)){
			if (changeGroupPtr == nullptr){
				changeGroupPtr = std::make_unique<istd::CChangeGroup>(nodes.front().paramPtr);
			}

			isValueUsed = value.WriteToParam(*node.paramPtr, *node.typePtr, errorMessage);
		}

		if (!isValueUsed){
			problems << QStringLiteral("%1: the stored value is not used: %2").arg(node.path, errorMessage);
		}
	}
}


// private methods

QStringList CStoredParamsSet::FindPaths(const CParamsSetHierarchy::Nodes& nodes, const FormerPaths& formerPaths) const
{
	QStringList paths(qsizetype(nodes.size()));
	paths[0] = nodes.front().path;

	// The value that is owned at one of the places goes first, then one that was only used there
	for (const bool isOwnerRequired : {true, false}){
		for (size_t nodeIndex = 1; nodeIndex < nodes.size(); ++nodeIndex){
			const CParamsSetHierarchy::Node& node = nodes[nodeIndex];
			QString& path = paths[qsizetype(nodeIndex)];

			if (path.isEmpty()){
				path = FindLinkedPath(node, paths, isOwnerRequired);
			}

			if (path.isEmpty()){
				path = FindFormerPath(formerPaths.value(node.path));
			}
		}
	}

	return paths;
}


QString CStoredParamsSet::FindLinkedPath(const CParamsSetHierarchy::Node& node, const QStringList& setPaths, bool isOwnerRequired) const
{
	for (const CParamsSetHierarchy::Place& place : node.places){
		const Links::const_iterator linkIter = m_links.constFind(PlaceId(setPaths[place.parentIndex], place.parameterId));
		if ((linkIter != m_links.constEnd()) && (linkIter->isOwner || !isOwnerRequired)){
			return linkIter->childPath;
		}
	}

	return QString();
}


QString CStoredParamsSet::FindFormerPath(const QString& formerPath) const
{
	const QStringList parameterIds = formerPath.split('/', Qt::SkipEmptyParts);
	if (parameterIds.isEmpty()){
		return QString();
	}

	QString path = QStringLiteral("/");
	for (const QString& parameterId : parameterIds){
		path = m_links.value(PlaceId(path, parameterId.toUtf8())).childPath;
	}

	return path;
}


} // namespace imtdb


