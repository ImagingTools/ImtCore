// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CConnectedProductRepresentation.h>


// Qt includes
#include <QtCore/QFileInfo>
#include <QtCore/QUuid>

// ImtCore includes
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/ConnectedProducts.h>


namespace imtauthgql
{


namespace
{


// An uploaded file is referred to by its ID; the download endpoint takes the extension of the file
QByteArray StripFileExtension(const QByteArray& attachmentId)
{
	const int dotIndex = attachmentId.lastIndexOf('.');

	return dotIndex > 0 ? attachmentId.left(dotIndex) : attachmentId;
}


} // namespace


// public static methods

void CConnectedProductRepresentation::SplitCatalogId(
			const QByteArray& catalogId,
			const imtauth::IServerEnrollmentStore* enrollmentStorePtr,
			QByteArray& productId,
			QByteArray& clientId)
{
	imtauth::IServerEnrollmentStore::Enrollment enrollment;
	if (enrollmentStorePtr != nullptr && enrollmentStorePtr->GetEnrollment(catalogId, enrollment) && !enrollment.productId.isEmpty()){
		productId = enrollment.productId;
		clientId = enrollment.clientId;

		return;
	}

	const int dashIndex = catalogId.indexOf('-');
	if (dashIndex > 0){
		productId = catalogId.left(dashIndex);
		clientId = catalogId.mid(dashIndex + 1);
	}
	else{
		productId = catalogId;
		clientId.clear();
	}
}


QString CConnectedProductRepresentation::GetConnectionStatus(const QByteArray& catalogId, const imtauth::IConnectedProductStatusProvider* statusProviderPtr, bool* isOnlinePtr)
{
	const bool isOnline = statusProviderPtr != nullptr && statusProviderPtr->IsProductConnected(catalogId);
	if (isOnlinePtr != nullptr){
		*isOnlinePtr = isOnline;
	}

	if (isOnline){
		return QStringLiteral("Online");
	}

	if (statusProviderPtr != nullptr && !statusProviderPtr->GetLastConnectedAt(catalogId).isValid()){
		return QStringLiteral("Never connected");
	}

	return QStringLiteral("Offline");
}


QString CConnectedProductRepresentation::GetLastConnectedAt(const QByteArray& catalogId, const imtauth::IConnectedProductStatusProvider* statusProviderPtr)
{
	const QDateTime lastConnectedAt = statusProviderPtr != nullptr ? statusProviderPtr->GetLastConnectedAt(catalogId) : QDateTime();

	return lastConnectedAt.isValid() ? lastConnectedAt.toLocalTime().toString("dd.MM.yyyy hh:mm:ss") : QString();
}


void CConnectedProductRepresentation::FillRepresentation(
			const imtauth::IConnectedProduct& product,
			const imtauth::IServerEnrollmentStore* enrollmentStorePtr,
			const imtauth::IConnectedProductStatusProvider* statusProviderPtr,
			sdl::V1_0::imtauth::CConnectedProductData& representation)
{
	const QByteArray catalogId = product.GetProductId();

	QByteArray productId;
	QByteArray clientId;
	SplitCatalogId(catalogId, enrollmentStorePtr, productId, clientId);
	representation.baseProductId = productId;
	representation.clientId = clientId;

	representation.location = product.GetLocation();
	representation.accessUrl = product.GetAccessUrl();
	representation.projectId = product.GetProjectId();

	bool isOnline = false;
	representation.status = GetConnectionStatus(catalogId, statusProviderPtr, &isOnline);
	representation.isOnline = isOnline;
	representation.lastConnectedAt = GetLastConnectedAt(catalogId, statusProviderPtr);

	imtsdl::TElementList<sdl::V1_0::imtauth::CConnectedProductCredential> credentials;
	for (const imtauth::IConnectedProduct::Credential& credential : product.GetCredentials()){
		sdl::V1_0::imtauth::CConnectedProductCredential credentialRepresentation;
		credentialRepresentation.id = credential.id;
		credentialRepresentation.title = credential.title;
		credentialRepresentation.login = credential.login;
		credentialRepresentation.hasPassword = !credential.protectedPassword.isEmpty();
		credentialRepresentation.note = credential.note;
		credentials.append(credentialRepresentation);
	}
	representation.credentials = credentials;

	imtsdl::TElementList<sdl::V1_0::imtauth::CConnectedProductAttachment> attachments;
	for (const imtauth::IConnectedProduct::Attachment& attachment : product.GetAttachments()){
		sdl::V1_0::imtauth::CConnectedProductAttachment attachmentRepresentation;
		attachmentRepresentation.id = attachment.id;
		attachmentRepresentation.fileName = attachment.fileName;
		attachmentRepresentation.mimeType = attachment.mimeType;
		attachmentRepresentation.url = GetAttachmentUrl(attachment);
		attachments.append(attachmentRepresentation);
	}
	representation.attachments = attachments;
}


bool CConnectedProductRepresentation::ApplyRepresentation(
			const sdl::V1_0::imtauth::CConnectedProductData& representation,
			const imtcrypt::ISecretProtector* secretProtectorPtr,
			imtauth::IConnectedProduct& product,
			QString& errorMessage)
{
	if (representation.location){
		product.SetLocation(*representation.location);
	}
	if (representation.accessUrl){
		product.SetAccessUrl(representation.accessUrl->trimmed());
	}
	if (representation.projectId){
		product.SetProjectId(*representation.projectId);
	}

	if (representation.credentials){
		const imtauth::IConnectedProduct::Credentials existingCredentials = product.GetCredentials();

		imtauth::IConnectedProduct::Credentials credentials;
		for (const auto& credentialRepresentation : *representation.credentials){
			if (!credentialRepresentation){
				continue;
			}

			imtauth::IConnectedProduct::Credential credential;
			credential.id = (credentialRepresentation->id && !credentialRepresentation->id->isEmpty())
						? QByteArray(*credentialRepresentation->id)
						: QUuid::createUuid().toString(QUuid::WithoutBraces).toUtf8();
			credential.title = credentialRepresentation->title ? QString(*credentialRepresentation->title) : QString();
			credential.login = credentialRepresentation->login ? QString(*credentialRepresentation->login) : QString();
			credential.note = credentialRepresentation->note ? QString(*credentialRepresentation->note) : QString();

			const QString password = credentialRepresentation->password ? QString(*credentialRepresentation->password) : QString();
			if (!password.isEmpty()){
				QByteArray protectedPassword;
				if (secretProtectorPtr == nullptr || !secretProtectorPtr->Protect(password.toUtf8(), protectedPassword)){
					errorMessage = QStringLiteral("Unable to protect the password of the credential '%1'").arg(credential.title);

					return false;
				}

				credential.protectedPassword = protectedPassword.toBase64();
			}
			else{
				// Responses never carry a password: an empty one keeps the stored password
				for (const imtauth::IConnectedProduct::Credential& existingCredential : existingCredentials){
					if (existingCredential.id == credential.id){
						credential.protectedPassword = existingCredential.protectedPassword;

						break;
					}
				}
			}

			credentials.append(credential);
		}

		product.SetCredentials(credentials);
	}

	if (representation.attachments){
		imtauth::IConnectedProduct::Attachments attachments;
		for (const auto& attachmentRepresentation : *representation.attachments){
			if (!attachmentRepresentation || !attachmentRepresentation->id || attachmentRepresentation->id->isEmpty()){
				continue;
			}

			imtauth::IConnectedProduct::Attachment attachment;
			attachment.id = StripFileExtension(*attachmentRepresentation->id);
			attachment.fileName = attachmentRepresentation->fileName ? QString(*attachmentRepresentation->fileName) : QString();
			attachment.mimeType = attachmentRepresentation->mimeType ? QString(*attachmentRepresentation->mimeType) : QString();
			attachments.append(attachment);
		}

		product.SetAttachments(attachments);
	}

	return true;
}


QString CConnectedProductRepresentation::GetAttachmentUrl(const imtauth::IConnectedProduct::Attachment& attachment)
{
	const QString extension = QFileInfo(attachment.fileName).suffix().toLower();
	if (extension.isEmpty()){
		return QStringLiteral("../../files/%1").arg(QString::fromUtf8(attachment.id));
	}

	return QStringLiteral("../../files/%1.%2").arg(QString::fromUtf8(attachment.id), extension);
}


} // namespace imtauthgql
