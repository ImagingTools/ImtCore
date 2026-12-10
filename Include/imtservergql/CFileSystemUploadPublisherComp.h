// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtfile/IFileUploadStateListener.h>
#include <imtfile/IFileUploadStateNotifier.h>
#include <imtservergql/CGqlWatchPublisherCompBase.h>


namespace imtservergql
{


/**
	Publishes OnFileUploadStateChanged of FileSystemUpload.sdl.
	Each subscription watches its upload through IFileUploadStateNotifier, in the context of the subscription request, and a change of
	the state of the upload goes to that subscriber only. The subscription ends the watch when the subscriber unsubscribes or its
	connection drops. The current state is not sent: a subscriber asks GetFileUploadStatus after subscribing.
*/
class CFileSystemUploadPublisherComp:
			public CGqlWatchPublisherCompBase,
			virtual public imtfile::IFileUploadStateListener
{
public:
	typedef CGqlWatchPublisherCompBase BaseClass;

	I_BEGIN_COMPONENT(CFileSystemUploadPublisherComp);
		I_ASSIGN(m_stateNotifierCompPtr, "StateNotifier", "Source of the changes of the states of the watched uploads", true, "StateNotifier");
	I_END_COMPONENT;

	// reimplemented (imtgql::IGqlSubscriberController)
	virtual bool RegisterSubscription(
				const QByteArray& subscriptionId,
				const imtgql::CGqlRequest& gqlRequest,
				const imtrest::IRequest& networkRequest,
				QString& errorMessage) override;

	// reimplemented (imtfile::IFileUploadStateListener)
	virtual void OnFileUploadStateChanged(
				const QByteArray& watchId,
				const QByteArray& uploadId,
				imtfile::IFileUploadProvider::UploadState state,
				const QString& message) override;

protected:
	// reimplemented (imtservergql::CGqlWatchPublisherCompBase)
	virtual bool AddWatch(const imtgql::CGqlRequest& gqlRequest, QByteArray& watchId, QString& errorMessage) override;
	virtual void RemoveWatch(const QByteArray& watchId) override;

private:
	I_REF(imtfile::IFileUploadStateNotifier, m_stateNotifierCompPtr);
};


} // namespace imtservergql
