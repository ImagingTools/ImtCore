// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtbase/CCompositeDifference.h>


// ACF includes
#include <istd/CChangeNotifier.h>
#include <iser/IArchive.h>
#include <iser/CArchiveTag.h>


namespace imtbase
{


// public methods

CCompositeDifference::CCompositeDifference(const iser::IObjectFactory* factoryPtr)
	:m_factoryPtr(factoryPtr)
{
}


void CCompositeDifference::SetObjectFactory(const iser::IObjectFactory* factoryPtr)
{
	m_factoryPtr = factoryPtr;
}


bool CCompositeDifference::AddChange(const IObjectChange& change)
{
	Changes changes = m_changes;
	if (!AppendCopy(change, changes)){
		return false;
	}

	istd::CChangeNotifier changeNotifier(this);

	m_changes = changes;

	return true;
}


// reimplemented (imtbase::ICompositeDifference)

int CCompositeDifference::GetChangesCount() const
{
	return int(m_changes.size());
}


const IObjectChange* CCompositeDifference::GetChange(int index) const
{
	if ((index < 0) || (index >= m_changes.size())){
		return nullptr;
	}

	return m_changes[index].GetPtr();
}


// reimplemented (imtbase::IObjectDifference)

bool CCompositeDifference::HasDifferences() const
{
	return !m_changes.isEmpty();
}


// reimplemented (iser::IObject)

QByteArray CCompositeDifference::GetFactoryId() const
{
	return GetTypeName();
}


// reimplemented (iser::ISerializable)

bool CCompositeDifference::Serialize(iser::IArchive& archive)
{
	static const iser::CArchiveTag changesTag("Changes", "Changes of the parts", iser::CArchiveTag::TT_MULTIPLE);
	static const iser::CArchiveTag changeTag("Change", "Change of a part", iser::CArchiveTag::TT_GROUP, &changesTag);

	const bool isStoring = archive.IsStoring();

	Changes changes;
	if (isStoring){
		changes = m_changes;
	}

	int changesCount = int(changes.size());
	if (!archive.BeginMultiTag(changesTag, changeTag, changesCount)){
		return false;
	}

	for (int i = 0; i < changesCount; ++i){
		if (!isStoring){
			changes.push_back(ChangePtr(new CObjectChange(m_factoryPtr)));
		}

		if (!archive.BeginTag(changeTag) || !changes[i]->Serialize(archive) || !archive.EndTag(changeTag)){
			return false;
		}
	}

	if (!archive.EndTag(changesTag)){
		return false;
	}

	if (!isStoring){
		istd::CChangeNotifier changeNotifier(this);

		m_changes = changes;
	}

	return true;
}


// reimplemented (istd::IChangeable)

int CCompositeDifference::GetSupportedOperations() const
{
	return SO_CLONE | SO_COPY | SO_RESET;
}


bool CCompositeDifference::CopyFrom(const IChangeable& object, CompatibilityMode /*mode*/)
{
	const ICompositeDifference* sourcePtr = dynamic_cast<const ICompositeDifference*>(&object);
	if (sourcePtr == nullptr){
		return false;
	}

	Changes changes;
	const int changesCount = sourcePtr->GetChangesCount();
	for (int i = 0; i < changesCount; ++i){
		const IObjectChange* changePtr = sourcePtr->GetChange(i);
		if ((changePtr == nullptr) || !AppendCopy(*changePtr, changes)){
			return false;
		}
	}

	istd::CChangeNotifier changeNotifier(this);

	m_changes = changes;

	return true;
}


istd::IChangeableUniquePtr CCompositeDifference::CloneMe(CompatibilityMode mode) const
{
	istd::IChangeableUniquePtr clonePtr(new CCompositeDifference(m_factoryPtr));
	if (clonePtr->CopyFrom(*this, mode)){
		return clonePtr;
	}

	return nullptr;
}


bool CCompositeDifference::ResetData(CompatibilityMode /*mode*/)
{
	istd::CChangeNotifier changeNotifier(this);

	m_changes.clear();

	return true;
}


// static methods

QByteArray CCompositeDifference::GetTypeName()
{
	return QByteArrayLiteral("CompositeDifference");
}


// private methods

bool CCompositeDifference::AppendCopy(const IObjectChange& change, Changes& changes) const
{
	ChangePtr changePtr(new CObjectChange(m_factoryPtr));
	if (!changePtr->CopyFrom(change)){
		return false;
	}

	changes.push_back(changePtr);

	return true;
}


} // namespace imtbase


