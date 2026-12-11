// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtservergql/CFileSystemPublisherComp.h>


// Qt includes
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

// ImtCore includes
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/FileSystem.h>


namespace imtservergql
{
namespace
{


/**
	The path of the folder of a subscription request; empty for the root.
*/
QString GetSubscribedPath(const sdl::V1_0::imtbase::COnFileSystemChangedGqlRequest& subscriptionRequest)
{
	const sdl::V1_0::imtbase::OnFileSystemChangedRequestArguments& arguments = subscriptionRequest.GetRequestedArguments();
	if (arguments.input.has_value() && arguments.input->path.has_value()){
		return *arguments.input->path;
	}

	return QString();
}


} // namespace


// public methods

// reimplemented (imtgql::IGqlSubscriberController)

bool CFileSystemPublisherComp::RegisterSubscription(
			const QByteArray& subscriptionId,
			const imtgql::CGqlRequest& gqlRequest,
			const imtrest::IRequest& networkRequest,
			QString& errorMessage)
{
	if (!m_changeNotifierCompPtr.IsValid()){
		errorMessage = QStringLiteral("Changes of the file system are not published");
		SendErrorMessage(0, QStringLiteral("Attribute 'ChangeNotifier' was not set"), "CFileSystemPublisherComp");

		return false;
	}

	const sdl::V1_0::imtbase::COnFileSystemChangedGqlRequest subscriptionRequest(gqlRequest, false);
	if (!subscriptionRequest.IsValid()){
		errorMessage = QStringLiteral("The subscription request is invalid");

		return false;
	}

	return BaseClass::RegisterSubscription(subscriptionId, gqlRequest, networkRequest, errorMessage);
}


// reimplemented (imtfile::IFileSystemChangeListener)

void CFileSystemPublisherComp::OnFileSystemChanged(const QByteArray& watchId, const QString& path)
{
	sdl::V1_0::imtbase::CFileSystemChangedEvent event;
	event.path = path;
	QJsonObject eventObject;
	if (!event.WriteToJsonObject(eventObject)){
		SendErrorMessage(0, QStringLiteral("Unable to write the change of the folder '%1'").arg(path), "CFileSystemPublisherComp");

		return;
	}

	PublishWatchEvent(
				watchId,
				sdl::V1_0::imtbase::COnFileSystemChangedGqlRequest::GetCommandId(),
				QJsonDocument(eventObject).toJson(QJsonDocument::Compact));
}


// protected methods

// reimplemented (imtservergql::CGqlWatchPublisherCompBase)

bool CFileSystemPublisherComp::AddWatch(const imtgql::CGqlRequest& gqlRequest, QByteArray& watchId, QString& errorMessage)
{
	// The notifier resolves the path and checks the access in the context of this subscription request
	const sdl::V1_0::imtbase::COnFileSystemChangedGqlRequest subscriptionRequest(gqlRequest, false);

	return m_changeNotifierCompPtr->AddWatch(GetSubscribedPath(subscriptionRequest), *this, watchId, errorMessage);
}


void CFileSystemPublisherComp::RemoveWatch(const QByteArray& watchId)
{
	if (m_changeNotifierCompPtr.IsValid()){
		m_changeNotifierCompPtr->RemoveWatch(watchId);
	}
}


} // namespace imtservergql
