// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CConnectedProduct.h>


// ACF includes
#include <iser/CArchiveTag.h>
#include <iser/IArchive.h>
#include <istd/CChangeNotifier.h>
#include <istd/TDelPtr.h>

// ImtCore includes
#include <imtcore/Version.h>


namespace imtauth
{


// The installation data: location, access URL, project, credentials and attachments
static const quint32 s_installationDataVersion = 24100;


// reimplemented (imtauth::IConnectedProduct)

QByteArray CConnectedProduct::GetProductId() const
{
	return m_productId;
}


void CConnectedProduct::SetProductId(const QByteArray& productId)
{
	if (m_productId != productId){
		istd::CChangeNotifier changeNotifier(this);

		m_productId = productId;
	}
}


QString CConnectedProduct::GetProductName() const
{
	return m_name;
}


void CConnectedProduct::SetProductName(const QString& name)
{
	if (m_name != name){
		istd::CChangeNotifier changeNotifier(this);

		m_name = name;
	}
}


QString CConnectedProduct::GetProductDescription() const
{
	return m_description;
}


void CConnectedProduct::SetProductDescription(const QString& description)
{
	if (m_description != description){
		istd::CChangeNotifier changeNotifier(this);

		m_description = description;
	}
}


QString CConnectedProduct::GetLocation() const
{
	return m_location;
}


void CConnectedProduct::SetLocation(const QString& location)
{
	if (m_location != location){
		istd::CChangeNotifier changeNotifier(this);

		m_location = location;
	}
}


QString CConnectedProduct::GetAccessUrl() const
{
	return m_accessUrl;
}


void CConnectedProduct::SetAccessUrl(const QString& accessUrl)
{
	if (m_accessUrl != accessUrl){
		istd::CChangeNotifier changeNotifier(this);

		m_accessUrl = accessUrl;
	}
}


QByteArray CConnectedProduct::GetProjectId() const
{
	return m_projectId;
}


void CConnectedProduct::SetProjectId(const QByteArray& projectId)
{
	if (m_projectId != projectId){
		istd::CChangeNotifier changeNotifier(this);

		m_projectId = projectId;
	}
}


IConnectedProduct::Credentials CConnectedProduct::GetCredentials() const
{
	return m_credentials;
}


void CConnectedProduct::SetCredentials(const Credentials& credentials)
{
	if (m_credentials != credentials){
		istd::CChangeNotifier changeNotifier(this);

		m_credentials = credentials;
	}
}


IConnectedProduct::Attachments CConnectedProduct::GetAttachments() const
{
	return m_attachments;
}


void CConnectedProduct::SetAttachments(const Attachments& attachments)
{
	if (m_attachments != attachments){
		istd::CChangeNotifier changeNotifier(this);

		m_attachments = attachments;
	}
}


// reimplemented (iser::ISerializable)

bool CConnectedProduct::Serialize(iser::IArchive& archive)
{
	istd::CChangeNotifier changeNotifier(archive.IsStoring() ? nullptr : this);

	quint32 imtCoreVersion;
	if (!archive.GetVersionInfo().GetVersionNumber(imtcore::VI_IMTCORE, imtCoreVersion)){
		imtCoreVersion = 0;
	}

	bool retVal = true;

	iser::CArchiveTag productIdTag("ProductId", "ID of the product", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(productIdTag);
	retVal = retVal && archive.Process(m_productId);
	retVal = retVal && archive.EndTag(productIdTag);

	iser::CArchiveTag nameTag("ProductName", "Name of the product", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(nameTag);
	retVal = retVal && archive.Process(m_name);
	retVal = retVal && archive.EndTag(nameTag);

	iser::CArchiveTag descriptionTag("ProductDescription", "Description of the product", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(descriptionTag);
	retVal = retVal && archive.Process(m_description);
	retVal = retVal && archive.EndTag(descriptionTag);

	if (imtCoreVersion >= s_installationDataVersion){
		iser::CArchiveTag locationTag("Location", "Installation site", iser::CArchiveTag::TT_LEAF);
		retVal = retVal && archive.BeginTag(locationTag);
		retVal = retVal && archive.Process(m_location);
		retVal = retVal && archive.EndTag(locationTag);

		iser::CArchiveTag accessUrlTag("AccessUrl", "Access URL", iser::CArchiveTag::TT_LEAF);
		retVal = retVal && archive.BeginTag(accessUrlTag);
		retVal = retVal && archive.Process(m_accessUrl);
		retVal = retVal && archive.EndTag(accessUrlTag);

		iser::CArchiveTag projectIdTag("ProjectId", "ID of the project", iser::CArchiveTag::TT_LEAF);
		retVal = retVal && archive.BeginTag(projectIdTag);
		retVal = retVal && archive.Process(m_projectId);
		retVal = retVal && archive.EndTag(projectIdTag);

		retVal = retVal && SerializeCredentials(archive);
		retVal = retVal && SerializeAttachments(archive);
	}
	else if (!archive.IsStoring()){
		m_location.clear();
		m_accessUrl.clear();
		m_projectId.clear();
		m_credentials.clear();
		m_attachments.clear();
	}

	return retVal;
}


// reimplemented (istd::IChangeable)

int CConnectedProduct::GetSupportedOperations() const
{
	return SO_COPY | SO_CLONE | SO_COMPARE | SO_RESET;
}


bool CConnectedProduct::CopyFrom(const istd::IChangeable& object, CompatibilityMode /*mode*/)
{
	const CConnectedProduct* sourcePtr = dynamic_cast<const CConnectedProduct*>(&object);
	if (sourcePtr == nullptr){
		return false;
	}

	istd::CChangeNotifier changeNotifier(this);

	m_productId = sourcePtr->m_productId;
	m_name = sourcePtr->m_name;
	m_description = sourcePtr->m_description;
	m_location = sourcePtr->m_location;
	m_accessUrl = sourcePtr->m_accessUrl;
	m_projectId = sourcePtr->m_projectId;
	m_credentials = sourcePtr->m_credentials;
	m_attachments = sourcePtr->m_attachments;

	return true;
}


bool CConnectedProduct::IsEqual(const istd::IChangeable& object) const
{
	const CConnectedProduct* sourcePtr = dynamic_cast<const CConnectedProduct*>(&object);

	return sourcePtr != nullptr
				&& m_productId == sourcePtr->m_productId
				&& m_name == sourcePtr->m_name
				&& m_description == sourcePtr->m_description
				&& m_location == sourcePtr->m_location
				&& m_accessUrl == sourcePtr->m_accessUrl
				&& m_projectId == sourcePtr->m_projectId
				&& m_credentials == sourcePtr->m_credentials
				&& m_attachments == sourcePtr->m_attachments;
}


istd::IChangeableUniquePtr CConnectedProduct::CloneMe(CompatibilityMode mode) const
{
	istd::TDelPtr<CConnectedProduct> clonePtr(new CConnectedProduct);
	if (clonePtr->CopyFrom(*this, mode)){
		return istd::IChangeableUniquePtr(clonePtr.PopPtr());
	}

	return nullptr;
}


bool CConnectedProduct::ResetData(CompatibilityMode /*mode*/)
{
	istd::CChangeNotifier changeNotifier(this);

	m_productId.clear();
	m_name.clear();
	m_description.clear();
	m_location.clear();
	m_accessUrl.clear();
	m_projectId.clear();
	m_credentials.clear();
	m_attachments.clear();

	return true;
}


// private methods

bool CConnectedProduct::SerializeCredentials(iser::IArchive& archive)
{
	int count = m_credentials.size();
	if (!archive.IsStoring()){
		m_credentials.clear();
	}

	iser::CArchiveTag credentialsTag("Credentials", "Access credentials", iser::CArchiveTag::TT_MULTIPLE);
	iser::CArchiveTag credentialTag("Credential", "Access credential", iser::CArchiveTag::TT_GROUP, &credentialsTag);

	bool retVal = archive.BeginMultiTag(credentialsTag, credentialTag, count);
	for (int index = 0; retVal && index < count; ++index){
		Credential credential;
		if (archive.IsStoring()){
			credential = m_credentials[index];
		}

		retVal = retVal && archive.BeginTag(credentialTag);

		iser::CArchiveTag idTag("Id", "Credential ID", iser::CArchiveTag::TT_LEAF);
		retVal = retVal && archive.BeginTag(idTag);
		retVal = retVal && archive.Process(credential.id);
		retVal = retVal && archive.EndTag(idTag);

		iser::CArchiveTag titleTag("Title", "Title", iser::CArchiveTag::TT_LEAF);
		retVal = retVal && archive.BeginTag(titleTag);
		retVal = retVal && archive.Process(credential.title);
		retVal = retVal && archive.EndTag(titleTag);

		iser::CArchiveTag loginTag("Login", "Login", iser::CArchiveTag::TT_LEAF);
		retVal = retVal && archive.BeginTag(loginTag);
		retVal = retVal && archive.Process(credential.login);
		retVal = retVal && archive.EndTag(loginTag);

		iser::CArchiveTag passwordTag("ProtectedPassword", "Protected password", iser::CArchiveTag::TT_LEAF);
		retVal = retVal && archive.BeginTag(passwordTag);
		retVal = retVal && archive.Process(credential.protectedPassword);
		retVal = retVal && archive.EndTag(passwordTag);

		iser::CArchiveTag noteTag("Note", "Note", iser::CArchiveTag::TT_LEAF);
		retVal = retVal && archive.BeginTag(noteTag);
		retVal = retVal && archive.Process(credential.note);
		retVal = retVal && archive.EndTag(noteTag);

		retVal = retVal && archive.EndTag(credentialTag);

		if (retVal && !archive.IsStoring()){
			m_credentials.append(credential);
		}
	}

	retVal = retVal && archive.EndTag(credentialsTag);

	return retVal;
}


bool CConnectedProduct::SerializeAttachments(iser::IArchive& archive)
{
	int count = m_attachments.size();
	if (!archive.IsStoring()){
		m_attachments.clear();
	}

	iser::CArchiveTag attachmentsTag("Attachments", "Additional files", iser::CArchiveTag::TT_MULTIPLE);
	iser::CArchiveTag attachmentTag("Attachment", "Additional file", iser::CArchiveTag::TT_GROUP, &attachmentsTag);

	bool retVal = archive.BeginMultiTag(attachmentsTag, attachmentTag, count);
	for (int index = 0; retVal && index < count; ++index){
		Attachment attachment;
		if (archive.IsStoring()){
			attachment = m_attachments[index];
		}

		retVal = retVal && archive.BeginTag(attachmentTag);

		iser::CArchiveTag idTag("Id", "Attachment ID", iser::CArchiveTag::TT_LEAF);
		retVal = retVal && archive.BeginTag(idTag);
		retVal = retVal && archive.Process(attachment.id);
		retVal = retVal && archive.EndTag(idTag);

		iser::CArchiveTag fileNameTag("FileName", "File name", iser::CArchiveTag::TT_LEAF);
		retVal = retVal && archive.BeginTag(fileNameTag);
		retVal = retVal && archive.Process(attachment.fileName);
		retVal = retVal && archive.EndTag(fileNameTag);

		iser::CArchiveTag mimeTypeTag("MimeType", "MIME type", iser::CArchiveTag::TT_LEAF);
		retVal = retVal && archive.BeginTag(mimeTypeTag);
		retVal = retVal && archive.Process(attachment.mimeType);
		retVal = retVal && archive.EndTag(mimeTypeTag);

		retVal = retVal && archive.EndTag(attachmentTag);

		if (retVal && !archive.IsStoring()){
			m_attachments.append(attachment);
		}
	}

	retVal = retVal && archive.EndTag(attachmentsTag);

	return retVal;
}


} // namespace imtauth