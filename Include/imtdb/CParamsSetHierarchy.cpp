// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdb/CParamsSetHierarchy.h>


// STL includes
#include <algorithm>

// Qt includes
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

// ACF includes
#include <iprm/ISelectionParam.h>
#include <iser/CJsonMemWriteArchive.h>

// ImtCore includes
#include <imtcrypt/ISecretParam.h>
#include <imtcrypt/ISecretTextParam.h>


namespace imtdb
{


namespace
{


/**
	Get what a parameter would write to a settings file. Some parameters are not made to be stored and write nothing, a secret in a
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


bool IsSecret(const iser::ISerializable& param)
{
	return		(dynamic_cast<const imtcrypt::ISecretParam*>(&param) != nullptr) ||
				(dynamic_cast<const imtcrypt::ISecretTextParam*>(&param) != nullptr);
}


bool IsSecretInStore(iser::ISerializable& param)
{
	QJsonObject content;

	return GetSerializedContent(param, content) && std::all_of(content.constBegin(), content.constEnd(), [](const QJsonValue& value){
		return value.toString().isEmpty();
	});
}


const IStoredParamType* FindType(const iser::ISerializable& param, const StoredParamTypes& types)
{
	for (const StoredParamTypePtr& typePtr : types){
		if (typePtr->IsParamSupported(param)){
			return typePtr.get();
		}
	}

	return nullptr;
}


} // anonymous namespace


// public methods

CParamsSetHierarchy::CParamsSetHierarchy(iprm::IParamsSet& paramsSet, const StoredParamTypes& types)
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


bool CParamsSetHierarchy::IsOwner(int nodeIndex, int placeIndex)
{
	return (nodeIndex > 0) && (placeIndex == 0);
}


const QStringList& CParamsSetHierarchy::GetProblems() const
{
	return m_problems;
}


// private methods

void CParamsSetHierarchy::AddParameters(int setIndex, iprm::IParamsSet& paramsSet, const StoredParamTypes& types)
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

		const Place place = {setIndex, parameterId};
		const void* identityPtr = dynamic_cast<const void*>(paramPtr);

		const QHash<const void*, int>::const_iterator indexIter = m_nodeIndices.constFind(identityPtr);
		if (indexIter != m_nodeIndices.constEnd()){
			m_nodes[size_t(*indexIter)].places << place;

			continue;
		}

		Node node;
		node.path = QStringLiteral("%1/%2").arg(setPath, QString::fromUtf8(parameterId));
		node.places << place;
		node.paramPtr = paramPtr;

		if (IsSecret(*paramPtr)){
			if (!IsSecretInStore(*paramPtr)){
				m_problems << QStringLiteral("%1: the secret is not in a secret store and is not stored").arg(node.path);
			}

			continue;
		}

		iprm::IParamsSet* childSetPtr = nullptr;

		node.typePtr = FindType(*paramPtr, types);
		if (node.typePtr != nullptr){
			QJsonObject content;
			if (GetSerializedContent(*paramPtr, content) && content.isEmpty()){
				continue;
			}

			const QString lostContent = node.typePtr->GetLostContent(*paramPtr);
			if (!lostContent.isEmpty()){
				m_problems << QStringLiteral("%1: %2").arg(node.path, lostContent);
			}
		}
		else{
			// A set with a selection gives the parameters of another set after each selection
			childSetPtr = dynamic_cast<iprm::IParamsSet*>(paramPtr);
			if ((childSetPtr == nullptr) || (dynamic_cast<const iprm::ISelectionParam*>(paramPtr) != nullptr)){
				m_problems << QStringLiteral("%1: the parameter is not stored, there is no type for it").arg(node.path);

				continue;
			}
		}

		const int nodeIndex = int(m_nodes.size());
		m_nodeIndices.insert(identityPtr, nodeIndex);
		m_nodes.push_back(node);

		if (childSetPtr != nullptr){
			AddParameters(nodeIndex, *childSetPtr, types);
		}
	}
}


} // namespace imtdb


