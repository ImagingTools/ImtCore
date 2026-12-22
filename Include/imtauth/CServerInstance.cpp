// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CServerInstance.h>


// ACF includes
#include <istd/CChangeNotifier.h>
#include <iser/CArchiveTag.h>
#include <iser/CPrimitiveTypesSerializer.h>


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


template <typename Value>
bool SerializeLeaf(iser::IArchive& archive, const QByteArray& tagId, const QByteArray& description, Value& value)
{
	iser::CArchiveTag tag(tagId, description, iser::CArchiveTag::TT_LEAF);

	bool retVal = archive.BeginTag(tag);
	retVal = retVal && archive.Process(value);
	retVal = retVal && archive.EndTag(tag);

	return retVal;
}


} // anonymous namespace


CServerInstance::CServerInstance()
	:m_status(S_PENDING)
{
}


// reimplemented (imtauth::IServerInstance)

QByteArray CServerInstance::GetProductId() const
{
	return m_productId;
}


void CServerInstance::SetProductId(const QByteArray& productId)
{
	AssignValue(*this, m_productId, productId);
}


QByteArray CServerInstance::GetClientProductId() const
{
	return m_clientProductId;
}


void CServerInstance::SetClientProductId(const QByteArray& clientProductId)
{
	AssignValue(*this, m_clientProductId, clientProductId);
}


QString CServerInstance::GetInstanceName() const
{
	return m_instanceName;
}


void CServerInstance::SetInstanceName(const QString& instanceName)
{
	AssignValue(*this, m_instanceName, instanceName);
}


QString CServerInstance::GetProductName() const
{
	return m_productName;
}


void CServerInstance::SetProductName(const QString& productName)
{
	AssignValue(*this, m_productName, productName);
}


QString CServerInstance::GetProductVersion() const
{
	return m_productVersion;
}


void CServerInstance::SetProductVersion(const QString& productVersion)
{
	AssignValue(*this, m_productVersion, productVersion);
}


QString CServerInstance::GetHostName() const
{
	return m_hostName;
}


void CServerInstance::SetHostName(const QString& hostName)
{
	AssignValue(*this, m_hostName, hostName);
}


QString CServerInstance::GetLastHostName() const
{
	return m_lastHostName;
}


void CServerInstance::SetLastHostName(const QString& hostName)
{
	AssignValue(*this, m_lastHostName, hostName);
}


QByteArray CServerInstance::GetSecretHash() const
{
	return m_secretHash;
}


void CServerInstance::SetSecretHash(const QByteArray& secretHash)
{
	AssignValue(*this, m_secretHash, secretHash);
}


IServerInstance::Status CServerInstance::GetStatus() const
{
	return m_status;
}


void CServerInstance::SetStatus(Status status)
{
	AssignValue(*this, m_status, status);
}


QByteArrayList CServerInstance::GetScopes() const
{
	return m_scopes;
}


void CServerInstance::SetScopes(const QByteArrayList& scopes)
{
	AssignValue(*this, m_scopes, scopes);
}


QByteArray CServerInstance::GetTokenId() const
{
	return m_tokenId;
}


void CServerInstance::SetTokenId(const QByteArray& tokenId)
{
	AssignValue(*this, m_tokenId, tokenId);
}


QDateTime CServerInstance::GetFirstSeenAt() const
{
	return m_firstSeenAt;
}


void CServerInstance::SetFirstSeenAt(const QDateTime& time)
{
	AssignValue(*this, m_firstSeenAt, time);
}


QDateTime CServerInstance::GetLastSeenAt() const
{
	return m_lastSeenAt;
}


void CServerInstance::SetLastSeenAt(const QDateTime& time)
{
	AssignValue(*this, m_lastSeenAt, time);
}


// reimplemented (iser::ISerializable)

bool CServerInstance::Serialize(iser::IArchive& archive)
{
	istd::CChangeNotifier notifier(archive.IsStoring() ? nullptr : this);

	bool retVal = true;

	retVal = retVal && SerializeLeaf(archive, "ProductId", "Product of the server", m_productId);
	retVal = retVal && SerializeLeaf(archive, "ClientProductId", "Client product its token is issued for", m_clientProductId);
	retVal = retVal && SerializeLeaf(archive, "InstanceName", "Name of the instance", m_instanceName);
	retVal = retVal && SerializeLeaf(archive, "ProductName", "Name of the product", m_productName);
	retVal = retVal && SerializeLeaf(archive, "ProductVersion", "Version of the product", m_productVersion);
	retVal = retVal && SerializeLeaf(archive, "HostName", "Host at the first registration", m_hostName);
	retVal = retVal && SerializeLeaf(archive, "LastHostName", "Host at the last request", m_lastHostName);
	retVal = retVal && SerializeLeaf(archive, "SecretHash", "Hash of the secret of the server", m_secretHash);

	QString statusText = ToString(m_status);
	retVal = retVal && SerializeLeaf(archive, "Status", "Pending, Authorized or Rejected", statusText);
	if (!archive.IsStoring()){
		retVal = retVal && FromString(statusText, m_status);
	}

	retVal = retVal && iser::CPrimitiveTypesSerializer::SerializeContainer<QByteArrayList>(archive, m_scopes, "Scopes", "Scope");
	retVal = retVal && SerializeLeaf(archive, "TokenId", "Token issued to the server", m_tokenId);

	iser::CArchiveTag firstSeenAtTag("FirstSeenAt", "Time of the first registration", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(firstSeenAtTag);
	retVal = retVal && iser::CPrimitiveTypesSerializer::SerializeDateTime(archive, m_firstSeenAt);
	retVal = retVal && archive.EndTag(firstSeenAtTag);

	iser::CArchiveTag lastSeenAtTag("LastSeenAt", "Time of the last request", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(lastSeenAtTag);
	retVal = retVal && iser::CPrimitiveTypesSerializer::SerializeDateTime(archive, m_lastSeenAt);
	retVal = retVal && archive.EndTag(lastSeenAtTag);

	return retVal;
}


// reimplemented (istd::IChangeable)

bool CServerInstance::CopyFrom(const IChangeable& object, CompatibilityMode /*mode*/)
{
	const IServerInstance* sourcePtr = dynamic_cast<const IServerInstance*>(&object);
	if (sourcePtr == nullptr){
		return false;
	}

	istd::CChangeNotifier notifier(this);

	m_productId = sourcePtr->GetProductId();
	m_clientProductId = sourcePtr->GetClientProductId();
	m_instanceName = sourcePtr->GetInstanceName();
	m_productName = sourcePtr->GetProductName();
	m_productVersion = sourcePtr->GetProductVersion();
	m_hostName = sourcePtr->GetHostName();
	m_lastHostName = sourcePtr->GetLastHostName();
	m_secretHash = sourcePtr->GetSecretHash();
	m_status = sourcePtr->GetStatus();
	m_scopes = sourcePtr->GetScopes();
	m_tokenId = sourcePtr->GetTokenId();
	m_firstSeenAt = sourcePtr->GetFirstSeenAt();
	m_lastSeenAt = sourcePtr->GetLastSeenAt();

	return true;
}


bool CServerInstance::IsEqual(const IChangeable& object) const
{
	const IServerInstance* otherPtr = dynamic_cast<const IServerInstance*>(&object);
	if (otherPtr == nullptr){
		return false;
	}

	return m_productId == otherPtr->GetProductId()
				&& m_clientProductId == otherPtr->GetClientProductId()
				&& m_instanceName == otherPtr->GetInstanceName()
				&& m_productName == otherPtr->GetProductName()
				&& m_productVersion == otherPtr->GetProductVersion()
				&& m_hostName == otherPtr->GetHostName()
				&& m_lastHostName == otherPtr->GetLastHostName()
				&& m_secretHash == otherPtr->GetSecretHash()
				&& m_status == otherPtr->GetStatus()
				&& m_scopes == otherPtr->GetScopes()
				&& m_tokenId == otherPtr->GetTokenId()
				&& m_firstSeenAt == otherPtr->GetFirstSeenAt()
				&& m_lastSeenAt == otherPtr->GetLastSeenAt();
}


istd::IChangeableUniquePtr CServerInstance::CloneMe(CompatibilityMode mode) const
{
	istd::IChangeableUniquePtr clonePtr(new CServerInstance);
	if (clonePtr->CopyFrom(*this, mode)){
		return clonePtr;
	}

	return nullptr;
}


bool CServerInstance::ResetData(CompatibilityMode /*mode*/)
{
	istd::CChangeNotifier notifier(this);

	m_productId.clear();
	m_clientProductId.clear();
	m_instanceName.clear();
	m_productName.clear();
	m_productVersion.clear();
	m_hostName.clear();
	m_lastHostName.clear();
	m_secretHash.clear();
	m_status = S_PENDING;
	m_scopes.clear();
	m_tokenId.clear();
	m_firstSeenAt = QDateTime();
	m_lastSeenAt = QDateTime();

	return true;
}


} // namespace imtauth


