// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdb/CParamsSetHierarchy.h>


// STL includes
#include <algorithm>

// Qt includes
#include <QtCore/QJsonDocument>

// ACF includes
#include <iprm/ISelectionParam.h>
#include <iser/CJsonMemWriteArchive.h>

// ImtCore includes
#include <imtcrypt/ISecretParam.h>
#include <imtcrypt/ISecretTextParam.h>


namespace imtdb
{


// public methods

CParamsSetHierarchy::CParamsSetHierarchy(iprm::IParamsSet& paramsSet, const CStoredParamTypes& types)
{
	Node node;
	node.path = QStringLiteral("/");
	node.paramPtr = &paramsSet;

	m_nodeIndices.insert(dynamic_cast<const void*>(&paramsSet), 0);
	m_nodes.push_back(node);

	AddParameters(0, paramsSet, types);
}


const CParamsSetHierarchy::Nodes& CParamsSetHierarchy::GetNodes() const
{
	return m_nodes;
}


const QStringList& CParamsSetHierarchy::GetProblems() const
{
	return m_problems;
}


// private methods

void CParamsSetHierarchy::AddParameters(int setIndex, iprm::IParamsSet& paramsSet, const CStoredParamTypes& types)
{
	const QString setPath = (setIndex > 0) ? m_nodes[size_t(setIndex)].path : QString();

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

		const void* identityPtr = dynamic_cast<const void*>(paramPtr);

		const QHash<const void*, int>::const_iterator indexIter = m_nodeIndices.constFind(identityPtr);
		if (indexIter != m_nodeIndices.constEnd()){
			m_nodes[size_t(*indexIter)].places << Place({setIndex, parameterId, false});

			continue;
		}

		Node node;
		node.path = QStringLiteral("%1/%2").arg(setPath, QString::fromUtf8(parameterId));
		node.places << Place({setIndex, parameterId, true});
		node.paramPtr = paramPtr;
		node.typePtr = types.FindType(*paramPtr);
		if (!IsStored(node)){
			continue;
		}

		const int nodeIndex = int(m_nodes.size());
		m_nodeIndices.insert(identityPtr, nodeIndex);
		m_nodes.push_back(node);

		if (node.typePtr == nullptr){
			AddParameters(nodeIndex, *GetParamsSet(*paramPtr), types);
		}
	}
}


bool CParamsSetHierarchy::IsStored(const Node& node)
{
	if (IsSecret(*node.paramPtr)){
		if (!IsSecretInStore(*node.paramPtr)){
			m_problems << QStringLiteral("%1: the secret is not in a secret store and is not stored").arg(node.path);
		}

		return false;
	}

	if (node.typePtr == nullptr){
		if (GetParamsSet(*node.paramPtr) == nullptr){
			m_problems << QStringLiteral("%1: the parameter is not stored, there is no type for it").arg(node.path);

			return false;
		}

		return true;
	}

	QJsonObject content;
	if (GetSerializedContent(*node.paramPtr, content) && content.isEmpty()){
		return false;
	}

	const QString lostContent = node.typePtr->GetLostContent(*node.paramPtr);
	if (!lostContent.isEmpty()){
		m_problems << QStringLiteral("%1: %2").arg(node.path, lostContent);
	}

	return true;
}


// private static methods

bool CParamsSetHierarchy::GetSerializedContent(iser::ISerializable& param, QJsonObject& content)
{
	iser::CJsonMemWriteArchive archive(nullptr, false);
	if (!param.Serialize(archive)){
		return false;
	}

	content = QJsonDocument::fromJson(archive.GetData()).object();

	return true;
}


bool CParamsSetHierarchy::IsSecret(const iser::ISerializable& param)
{
	return		(dynamic_cast<const imtcrypt::ISecretParam*>(&param) != nullptr) ||
				(dynamic_cast<const imtcrypt::ISecretTextParam*>(&param) != nullptr);
}


bool CParamsSetHierarchy::IsSecretInStore(iser::ISerializable& param)
{
	QJsonObject content;
	if (!GetSerializedContent(param, content)){
		return false;
	}

	return std::all_of(content.constBegin(), content.constEnd(), [](const QJsonValue& value){
		return value.toString().isEmpty();
	});
}


iprm::IParamsSet* CParamsSetHierarchy::GetParamsSet(iser::ISerializable& param)
{
	return (dynamic_cast<const iprm::ISelectionParam*>(&param) == nullptr) ? dynamic_cast<iprm::IParamsSet*>(&param) : nullptr;
}


} // namespace imtdb


