// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <icomp/TModelCompWrap.h>
#include <icomp/TMakeComponentWrap.h>

// ImtCore includes
#include <imtclientgql/CApiClientComp.h>
#include <imtclientgql/CAsyncApiClientComp.h>
#include <imtclientgql/CGqlClientSyncAdapterComp.h>
#include <imtclientgql/CGqlHeartbeatCheckerComp.h>
#include <imtclientgql/CGqlClientEngineComp.h>
#include <imtclientgql/CGqlObjectCollectionComp.h>
#include <imtclientgql/CGqlRemoteRepresentationControllerCompBase.h>
#include <imtclientgql/CGqlRemoteRepresentationControllerComp.h>
#include <imtclientgql/CSubscriptionManagerComp.h>
#include <imtclientgql/CEnrollingServerCredentialProviderComp.h>
#include <imtclientgql/CWebSocketClientComp.h>
#include <imtclientgql/CModelSubscriberComp.h>
#include <imtclientgql/CGqlHierarchicalStructureDelegateComp.h>
#include <imtclientgql/CConnectionStatusSubscriberComp.h>
#include <imtclientgql/CRemoteDocumentRevisionControllerComp.h>
#include <imtclientgql/CRemoteObjectCollectionControllerComp.h>
#include <imtclientgql/CObjectCollectionSubscriberComp.h>
#include <imtclientgql/CRemoteCollectionDocumentServiceControllerComp.h>
#include <imtclientgql/CRemoteCommandsControllerComp.h>
#include <imtclientgql/CRemoteFileSystemStructureProviderComp.h>
#include <imtclientgql/CRemoteFileSystemChangeNotifierComp.h>
#include <imtclientgql/CRemoteFilterableSelectControllerComp.h>
#include <imtclientgql/CRemoteServiceInfoComp.h>
#include <imtclientgql/CSimpleConnectionCheckerComp.h>
#include <imtclientgql/CAsyncConnectionCheckerComp.h>


/**
	ImtClientGqlPck package
*/
namespace ImtClientGqlPck
{


typedef imtclientgql::CApiClientComp ApiClient;
typedef icomp::TModelCompWrap<imtclientgql::CEnrollingServerCredentialProviderComp> EnrollingServerCredentialProvider;
typedef imtclientgql::CAsyncApiClientComp AsyncApiClient;
typedef imtclientgql::CGqlClientSyncAdapterComp GqlClientSyncAdapter;
typedef icomp::TModelCompWrap<imtclientgql::CGqlHeartbeatCheckerComp> GqlHeartbeatChecker;
typedef imtclientgql::CGqlClientEngineComp GraphQLClientEngine;
typedef icomp::TModelCompWrap<imtclientgql::CGqlObjectCollectionComp> GqlObjectCollection;
/// \todo change alias of CGqlRemoteRepresentationControllerCompBase and CGqlRemoteRepresentationControllerComp
typedef imtclientgql::CGqlRemoteRepresentationControllerCompBase GraphQLRemoteRepresentationController;
typedef imtclientgql::CGqlRemoteRepresentationControllerComp PumaGqlRemoteRepresentationController;
typedef imtclientgql::CSubscriptionManagerComp SubscriptionManager;
typedef imtclientgql::CWebSocketClientComp WebSocketClient;
typedef imtclientgql::CModelSubscriberComp ModelSubscriber;
typedef imtclientgql::CGqlHierarchicalStructureDelegateComp GqlHierarchicalStructureDelegate;
typedef icomp::TModelCompWrap<imtclientgql::CConnectionStatusSubscriberComp> ConnectionStatusSubscriber;
typedef imtclientgql::CRemoteDocumentRevisionControllerComp RemoteDocumentRevisionController;
typedef imtclientgql::CRemoteObjectCollectionControllerComp RemoteObjectCollectionController;
typedef imtclientgql::CRemoteCollectionDocumentServiceControllerComp RemoteCollectionDocumentServiceController;
typedef imtclientgql::CObjectCollectionSubscriberComp ObjectCollectionSubscriber;
typedef imtclientgql::CRemoteCommandsControllerComp RemoteCommandsController;
typedef imtclientgql::CRemoteFileSystemStructureProviderComp RemoteFileSystemStructureProvider;
typedef imtclientgql::CRemoteFileSystemChangeNotifierComp RemoteFileSystemChangeNotifier;
typedef imtclientgql::CRemoteFilterableSelectControllerComp RemoteFilterableSelectController;
typedef imtclientgql::CRemoteServiceInfoComp RemoteServiceInfo;
typedef imtclientgql::CSimpleConnectionCheckerComp SimpleConnectionChecker;
typedef icomp::TModelCompWrap<imtclientgql::CAsyncConnectionCheckerComp> AsyncConnectionChecker;


} // namespace ImtClientGqlPck

