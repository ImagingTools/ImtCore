// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CContractMemberAcceptance.h>


// ACF includes
#include <iser/CArchiveTag.h>
#include <iser/CPrimitiveTypesSerializer.h>
#include <istd/CChangeNotifier.h>


namespace imtauth
{


namespace
{


template <typename Value>
void AssignValue(istd::IChangeable& object, Value& member, const Value& value)
{
	if (member != value){
		istd::CChangeNotifier notifier(&object);

		member = value;
	}
}


} // anonymous namespace


// public methods

CContractMemberAcceptance::CContractMemberAcceptance():
	m_isAccepted(false),
	m_revision(0)
{
}


// reimplemented (imtauth::IContractMemberAcceptance)

QByteArray CContractMemberAcceptance::GetContractId() const
{
	return m_contractId;
}


void CContractMemberAcceptance::SetContractId(const QByteArray& value)
{
	AssignValue(*this, m_contractId, value);
}


QByteArray CContractMemberAcceptance::GetUserId() const
{
	return m_userId;
}


void CContractMemberAcceptance::SetUserId(const QByteArray& value)
{
	AssignValue(*this, m_userId, value);
}


bool CContractMemberAcceptance::IsAccepted() const
{
	return m_isAccepted;
}


void CContractMemberAcceptance::SetAccepted(bool value)
{
	AssignValue(*this, m_isAccepted, value);
}


int CContractMemberAcceptance::GetRevision() const
{
	return m_revision;
}


void CContractMemberAcceptance::SetRevision(int value)
{
	AssignValue(*this, m_revision, value);
}


QByteArray CContractMemberAcceptance::GetContentHash() const
{
	return m_contentHash;
}


void CContractMemberAcceptance::SetContentHash(const QByteArray& value)
{
	AssignValue(*this, m_contentHash, value);
}


QString CContractMemberAcceptance::GetComment() const
{
	return m_comment;
}


void CContractMemberAcceptance::SetComment(const QString& value)
{
	AssignValue(*this, m_comment, value);
}


QDateTime CContractMemberAcceptance::GetAnsweredAt() const
{
	return m_answeredAt;
}


void CContractMemberAcceptance::SetAnsweredAt(const QDateTime& value)
{
	AssignValue(*this, m_answeredAt, value);
}


// reimplemented (iser::ISerializable)

bool CContractMemberAcceptance::Serialize(iser::IArchive& archive)
{
	istd::CChangeNotifier notifier(archive.IsStoring() ? nullptr : this);

	bool retVal = true;

	iser::CArchiveTag contractIdTag("ContractId", "Contract ID", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(contractIdTag);
	retVal = retVal && archive.Process(m_contractId);
	retVal = retVal && archive.EndTag(contractIdTag);

	iser::CArchiveTag userIdTag("UserId", "User ID", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(userIdTag);
	retVal = retVal && archive.Process(m_userId);
	retVal = retVal && archive.EndTag(userIdTag);

	iser::CArchiveTag isAcceptedTag("IsAccepted", "Is accepted", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(isAcceptedTag);
	retVal = retVal && archive.Process(m_isAccepted);
	retVal = retVal && archive.EndTag(isAcceptedTag);

	iser::CArchiveTag revisionTag("Revision", "Revision", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(revisionTag);
	retVal = retVal && archive.Process(m_revision);
	retVal = retVal && archive.EndTag(revisionTag);

	iser::CArchiveTag contentHashTag("ContentHash", "Content hash", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(contentHashTag);
	retVal = retVal && archive.Process(m_contentHash);
	retVal = retVal && archive.EndTag(contentHashTag);

	iser::CArchiveTag commentTag("Comment", "Comment", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(commentTag);
	retVal = retVal && archive.Process(m_comment);
	retVal = retVal && archive.EndTag(commentTag);

	iser::CArchiveTag answeredAtTag("AnsweredAt", "Answered at", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(answeredAtTag);
	retVal = retVal && iser::CPrimitiveTypesSerializer::SerializeDateTime(archive, m_answeredAt);
	retVal = retVal && archive.EndTag(answeredAtTag);

	return retVal;
}


// reimplemented (istd::IChangeable)

bool CContractMemberAcceptance::CopyFrom(const IChangeable& object, CompatibilityMode /*mode*/)
{
	const IContractMemberAcceptance* sourcePtr = dynamic_cast<const IContractMemberAcceptance*>(&object);
	if (sourcePtr == nullptr){
		return false;
	}

	istd::CChangeNotifier notifier(this);

	m_contractId = sourcePtr->GetContractId();
	m_userId = sourcePtr->GetUserId();
	m_isAccepted = sourcePtr->IsAccepted();
	m_revision = sourcePtr->GetRevision();
	m_contentHash = sourcePtr->GetContentHash();
	m_comment = sourcePtr->GetComment();
	m_answeredAt = sourcePtr->GetAnsweredAt();

	return true;
}


bool CContractMemberAcceptance::IsEqual(const IChangeable& object) const
{
	const IContractMemberAcceptance* otherPtr = dynamic_cast<const IContractMemberAcceptance*>(&object);
	if (otherPtr == nullptr){
		return false;
	}

	return m_contractId == otherPtr->GetContractId()
				&& m_userId == otherPtr->GetUserId()
				&& m_isAccepted == otherPtr->IsAccepted()
				&& m_revision == otherPtr->GetRevision()
				&& m_contentHash == otherPtr->GetContentHash()
				&& m_comment == otherPtr->GetComment()
				&& m_answeredAt == otherPtr->GetAnsweredAt();
}


istd::IChangeableUniquePtr CContractMemberAcceptance::CloneMe(CompatibilityMode mode) const
{
	istd::IChangeableUniquePtr clonePtr(new CContractMemberAcceptance);
	if (clonePtr->CopyFrom(*this, mode)){
		return clonePtr;
	}

	return nullptr;
}


bool CContractMemberAcceptance::ResetData(CompatibilityMode /*mode*/)
{
	istd::CChangeNotifier notifier(this);

	m_contractId.clear();
	m_userId.clear();
	m_isAccepted = false;
	m_revision = 0;
	m_contentHash.clear();
	m_comment.clear();
	m_answeredAt = QDateTime();

	return true;
}


} // namespace imtauth


