// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtfile/IFileSystemChangeNotifier.h>
#include <imtservergql/CGqlWatchPublisherCompBase.h>


namespace imtservergql
{


/**
	Publishes OnFileSystemChanged of FileSystem.sdl.
	Each subscription watches its folder through IFileSystemChangeNotifier, in the context of the subscription request,
	and a change of the folder goes to that subscriber only. The subscription ends the watch when the subscriber
	unsubscribes or its connection drops. The notifier reports a change once the watch works (see
	IFileSystemChangeNotifier::AddWatch), so a subscriber that read the folder before subscribing misses no change.
	With a remote provider as the source it relays the subscription of another server.
*/
class CFileSystemPublisherComp:
			public CGqlWatchPublisherCompBase,
			virtual public imtfile::IFileSystemChangeListener
{
public:
	typedef CGqlWatchPublisherCompBase BaseClass;

	I_BEGIN_COMPONENT(CFileSystemPublisherComp);
		I_ASSIGN(m_changeNotifierCompPtr, "ChangeNotifier", "Source of the changes of the watched folders", true, "ChangeNotifier");
	I_END_COMPONENT;

	// reimplemented (imtgql::IGqlSubscriberController)
	virtual bool RegisterSubscription(
				const QByteArray& subscriptionId,
				const imtgql::CGqlRequest& gqlRequest,
				const imtrest::IRequest& networkRequest,
				QString& errorMessage) override;

	// reimplemented (imtfile::IFileSystemChangeListener)
	virtual void OnFileSystemChanged(const QByteArray& watchId, const QString& path) override;

protected:
	// reimplemented (imtservergql::CGqlWatchPublisherCompBase)
	virtual bool AddWatch(const imtgql::CGqlRequest& gqlRequest, QByteArray& watchId, QString& errorMessage) override;
	virtual void RemoveWatch(const QByteArray& watchId) override;

private:
	I_REF(imtfile::IFileSystemChangeNotifier, m_changeNotifierCompPtr);
};


} // namespace imtservergql
