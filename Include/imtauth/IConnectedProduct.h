// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <iser/ISerializable.h>
#include <istd/TInterfacePtr.h>


namespace imtauth
{


/**
	A product installed at a site and connected to the authorization server: the catalog entry its server tokens refer to.
	The token stays the only identity of a server.
*/
class IConnectedProduct: virtual public iser::ISerializable
{
public:
	/**
		Access credential of the installation. The password is kept only in protected (encrypted) form.
	*/
	struct Credential
	{
		QByteArray id;
		QString title;
		QString login;
		QByteArray protectedPassword;	///< Base64 of the secret protector output, never the plain password.
		QString note;

		bool operator==(const Credential& other) const
		{
			return id == other.id
						&& title == other.title
						&& login == other.login
						&& protectedPassword == other.protectedPassword
						&& note == other.note;
		}

		bool operator!=(const Credential& other) const
		{
			return !(*this == other);
		}
	};

	typedef QList<Credential> Credentials;

	/**
		Additional file kept in an attachment storage.
	*/
	struct Attachment
	{
		QByteArray id;
		QString fileName;
		QString mimeType;

		bool operator==(const Attachment& other) const
		{
			return id == other.id && fileName == other.fileName && mimeType == other.mimeType;
		}

		bool operator!=(const Attachment& other) const
		{
			return !(*this == other);
		}
	};

	typedef QList<Attachment> Attachments;

	/**
		ID of the catalog entry: <ProductId>-<ClientId> for an installation, the product ID for this server.
	*/
	virtual QByteArray GetProductId() const = 0;
	virtual void SetProductId(const QByteArray& productId) = 0;
	virtual QString GetProductName() const = 0;
	virtual void SetProductName(const QString& name) = 0;
	virtual QString GetProductDescription() const = 0;
	virtual void SetProductDescription(const QString& description) = 0;

	/**
		Installation site (customer, address, premises).
	*/
	virtual QString GetLocation() const = 0;
	virtual void SetLocation(const QString& location) = 0;
	virtual QString GetAccessUrl() const = 0;
	virtual void SetAccessUrl(const QString& accessUrl) = 0;

	/**
		ID of the project the installation belongs to; empty if none.
	*/
	virtual QByteArray GetProjectId() const = 0;
	virtual void SetProjectId(const QByteArray& projectId) = 0;
	virtual Credentials GetCredentials() const = 0;
	virtual void SetCredentials(const Credentials& credentials) = 0;
	virtual Attachments GetAttachments() const = 0;
	virtual void SetAttachments(const Attachments& attachments) = 0;
};


typedef istd::TUniqueInterfacePtr<IConnectedProduct> IConnectedProductUniquePtr;


} // namespace imtauth
