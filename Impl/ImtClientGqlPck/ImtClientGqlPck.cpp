// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "ImtClientGqlPck.h"


// ACF includes
#include <icomp/export.h>


namespace ImtClientGqlPck
{


I_EXPORT_PACKAGE(
			"ImtClientGqlPck",
			"Client GraphQL component package",
			IM_PROJECT("\"ImagingTools Core Framework\"") IM_COMPANY("ImagingTools"));

I_EXPORT_COMPONENT(
			EnrollingServerCredentialProvider,
			"Token of this server obtained by asking the remote server to connect it, approved there",
			"Enrolling Server Credential Provider");

I_EXPORT_COMPONENT(
			ApiClient,
			"General API client",
			"GraphQL API Client");

I_EXPORT_COMPONENT(
			AsyncApiClient,
			"Asynchronous GraphQL API client",
			"Async GraphQL API Client");

I_EXPORT_COMPONENT(
			GqlClientSyncAdapter,
			"Synchronous IGqlClient adapter on top of an IAsyncGqlClient",
			"GraphQL Client Sync Adapter");

I_EXPORT_COMPONENT(
			GqlHeartbeatChecker,
			"Connection status of a GraphQL server, checked by periodic GetApplicationInfo requests",
			"GraphQL Heartbeat Connection Status Checker");

I_EXPORT_COMPONENT(
			GraphQLClientEngine,
			"GraphQLClientEngine",
			"GraphQL Client Engine");

I_EXPORT_COMPONENT(
			GqlObjectCollection,
			"GraphQl based object collection",
			"GraphQl Gql Object Collection");

I_EXPORT_COMPONENT(
			GraphQLRemoteRepresentationController,
			"GraphQL remote representation controller",
			"GraphQL Gql Api Client Controller User");

I_EXPORT_COMPONENT(
			PumaGqlRemoteRepresentationController,
			"Puma GraphQL remote representation controller",
			"Puma GraphQL Gql Api Client Controller User");

I_EXPORT_COMPONENT(
			SubscriptionManager,
			"Subscription manager for a client",
			"GraphQl Service Subscription  Manager");

I_EXPORT_COMPONENT(
			WebSocketClient,
			"The client for 'CWebSocketServer'",
			"Rest WebSocket Client");

I_EXPORT_COMPONENT(
			ModelSubscriber,
			"Subscription controller",
			"Subscription Controller");

I_EXPORT_COMPONENT(
			GqlHierarchicalStructureDelegate,
			"GraphQl structure delegate",
			"GraphQl Hierarchical Structure Delegate");

I_EXPORT_COMPONENT(
			ConnectionStatusSubscriber,
			"Connection status subscriber",
			"Connection Status Subscriber");

I_EXPORT_COMPONENT(
			RemoteDocumentRevisionController,
			"Remote document revision controller",
			"Remote Document Revision Controller");

I_EXPORT_COMPONENT(
			RemoteObjectCollectionController,
			"Remote object collection controller",
			"Remote Object Collection Controller");

I_EXPORT_COMPONENT(
			RemoteCollectionDocumentServiceController,
			"Remote collection document manager controller",
			"Remote Collection Document Manager Controller");

I_EXPORT_COMPONENT(
			ObjectCollectionSubscriber,
			"Object collection subscriber",
			"Object Collection Subscriber");

I_EXPORT_COMPONENT(
			RemoteCommandsController,
			"Remote commands controller",
			"Remote Commands Controller");

I_EXPORT_COMPONENT(
			RemoteFileSystemStructureProvider,
			"Remote file system structure provider forwarding browse requests through IGqlClient",
			"Remote File System Structure Provider Folder Browser");

I_EXPORT_COMPONENT(
			RemoteFileSystemChangeNotifier,
			"Changes of the folders of a remote file system through its subscription OnFileSystemChanged",
			"Remote File System Change Notifier Subscription Folder");

I_EXPORT_COMPONENT(
			RemoteFilterableSelectController,
			"Remote filterable select controller",
			"Remote Filterable Select Controller");

I_EXPORT_COMPONENT(
			RemoteServiceInfo,
			"Runtime status and version of a remote service the application depends on, requested by GetApplicationInfo on each connection",
			"Remote Service Info Status Version Build Time Dependencies");

I_EXPORT_COMPONENT(
			SimpleConnectionChecker,
			"Simple internet connection checker",
			"Simple Internet Connection Checker");

I_EXPORT_COMPONENT(
			AsyncConnectionChecker,
			"Async connection checker",
			"Async Connection Checker");


} // namespace ImtClientGqlPck

