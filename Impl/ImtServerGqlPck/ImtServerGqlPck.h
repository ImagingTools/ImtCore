// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <ibase/TMakeModelObserverCompWrap.h>
#include <icomp/TModelCompWrap.h>
#include <icomp/TMakeComponentWrap.h>

// ImtCore includes
#include <imtservergql/CHttpGraphQLServletComp.h>
#include <imtservergql/CAuthenticationGuardServletComp.h>
#include <imtservergql/CGqlDemultiplexerComp.h>
#include <imtservergql/CGqlRepresentationDataControllerComp.h>
#include <imtservergql/CUserSettingsControllerComp.h>
#include <imtservergql/CGqlRepresentationJoinerComp.h>
#include <imtservergql/CApplicationInfoControllerComp.h>
#include <imtservergql/CSerializableObjectCollectionControllerComp.h>
#include <imtservergql/CGqlContextControllerComp.h>
#include <imtservergql/CObjectProviderComp.h>
#include <imtservergql/CWebSocketServletComp.h>
#include <imtservergql/CServerTokenReceiverComp.h>
#include <imtservergql/CCollectionObjectProviderComp.h>
#include <imtservergql/COperationContextControllerComp.h>
#include <imtservergql/CObjectCollectionChangeNotifierComp.h>
#include <imtservergql/CModelChangeNotifierComp.h>
#include <imtservergql/CModelPublisherComp.h>
#include <imtservergql/CStructureSubscriberControllerComp.h>
#include <imtservergql/CBroadcastMessageConsumerControllerComp.h>
#include <imtservergql/CBroadcastMessageConsumerSubscriberComp.h>
#include <imtservergql/CSlaveSubscriberControllerComp.h>
#include <imtservergql/CGqlSearchControllerComp.h>
#include <imtservergql/CTableViewParamControllerComp.h>
#include <imtservergql/CConnectionStatusSubscriberControllerComp.h>
#include <imtservergql/CAccessChangePublisherComp.h>
#include <imtservergql/CHeadersDataProviderComp.h>
#include <imtservergql/CDocumentRevisionControllerComp.h>
#include <imtservergql/CCommandsControllerComp.h>
#include <imtservergql/CSettingsControllerComp.h>
#include <imtservergql/CServerSettingsControllerComp.h>
#include <imtservergql/CProgressManagerPublisherComp.h>
#include <imtservergql/CGqlCollectionImportControllerComp.h>
#include <imtservergql/CCollectionImportControllerComp.h>
#include <imtservergql/CDocumentShareControllerComp.h>
#include <imtservergql/CCollectionImportJobParamsFillerComp.h>
#include <imtservergql/CCollectionDocumentServiceControllerComp.h>
#include <imtservergql/CCollectionDocumentServicePublisherComp.h>
#include <imtservergql/CPublisherSubscriberBridgeComp.h>
#include <imtservergql/CDocumentServiceSubscriberBridgeComp.h>
#include <imtservergql/CAuthenticationManagerComp.h>
#include <imtservergql/CSimpleGqlContextCreatorComp.h>
#include <imtservergql/CFilterableSelectControllerComp.h>
#include <imtservergql/CFileSystemControllerComp.h>
#include <imtservergql/CFileSystemPublisherComp.h>
#include <imtservergql/CFileSystemUploadControllerComp.h>
#include <imtservergql/CFileSystemUploadPublisherComp.h>
#include <imtservergql/CUserGroupParamsSetJoinerComp.h>


/**
	ImtServerGqlPck package
*/
namespace ImtServerGqlPck
{


typedef imtservergql::CHttpGraphQLServletComp GraphQLServlet;
typedef imtservergql::CAuthenticationGuardServletComp AuthenticationGuardServlet;
typedef imtservergql::CWebSocketServletComp WebSocketServlet;
typedef imtservergql::CServerTokenReceiverComp ServerTokenReceiver;
typedef imtservergql::CGqlDemultiplexerComp GraphQLDemultiplexer;
typedef imtservergql::CGqlRepresentationDataControllerComp GqlRepresentationDataController;
typedef imtservergql::CUserSettingsControllerComp UserSettingsController;
typedef imtservergql::CGqlRepresentationJoinerComp GqlRepresentationJoiner;
typedef imtservergql::CApplicationInfoControllerComp ApplicationInfoController;
typedef imtservergql::CGqlContextControllerComp GqlContextController;
typedef imtservergql::CObjectProviderComp ObjectProvider;
typedef imtservergql::CCollectionObjectProviderComp CollectionObjectProvider;
typedef imtservergql::CSerializableObjectCollectionControllerComp SerializableObjectCollectionController;
typedef imtservergql::COperationContextControllerComp OperationContextController;
typedef imtservergql::CObjectCollectionChangeNotifierComp ObjectCollectionChangeNotifier;
typedef imtservergql::CModelChangeNotifierComp ModelChangeNotifier;
typedef imtservergql::CModelPublisherComp ModelPublisher;
typedef imtservergql::CStructureSubscriberControllerComp StructureSubscriberController;
typedef imtservergql::CBroadcastMessageConsumerControllerComp BroadcastMessageConsumerController;
typedef imtservergql::CBroadcastMessageConsumerSubscriberComp BroadcastMessageConsumerSubscriber;
typedef imtservergql::CSlaveSubscriberControllerComp SlaveSubscriberController;
typedef imtservergql::CGqlSearchControllerComp GqlSearchController;
typedef imtservergql::CTableViewParamControllerComp TableViewParamController;
typedef imtservergql::CConnectionStatusSubscriberControllerComp ConnectionStatusSubscriberController;
typedef imtservergql::CAccessChangePublisherComp AccessChangePublisher;
typedef imtservergql::CHeadersDataProviderComp HeadersDataProvider;
typedef imtservergql::CDocumentRevisionControllerComp DocumentRevisionController;
typedef imtservergql::CCommandsControllerComp CommandsController;
typedef imtservergql::CSettingsControllerComp SettingsController;
typedef imtservergql::CServerSettingsControllerComp ServerSettingsController;
typedef imtservergql::CProgressManagerPublisherComp ProgressManagerPublisher;
typedef imtservergql::CGqlCollectionImportControllerComp GqlCollectionImportController;
typedef imtservergql::CCollectionImportControllerComp CollectionImportController;
typedef imtservergql::CDocumentShareControllerComp DocumentShareController;
typedef imtservergql::CCollectionImportJobParamsFillerComp CollectionImportJobParamsFiller;
typedef imtservergql::CCollectionDocumentServiceControllerComp CollectionDocumentServiceController;
typedef imtservergql::CCollectionDocumentServicePublisherComp CollectionDocumentServicePublisher;
typedef icomp::TModelCompWrap<imtservergql::CPublisherSubscriberBridgeComp> PublisherSubscriberBridge;
typedef imtservergql::CDocumentServiceSubscriberBridgeComp DocumentServiceSubscriberBridge;
typedef imtservergql::CAuthenticationManagerComp AuthenticationManager;
typedef imtservergql::CSimpleGqlContextCreatorComp SimpleGqlContextCreator;
typedef imtservergql::CFilterableSelectControllerComp FilterableSelectController;
typedef imtservergql::CUserGroupParamsSetJoinerComp UserGroupParamsSetJoiner;
typedef imtservergql::CFileSystemControllerComp FileSystemController;
typedef imtservergql::CFileSystemPublisherComp FileSystemPublisher;
typedef imtservergql::CFileSystemUploadControllerComp FileSystemUploadController;
typedef imtservergql::CFileSystemUploadPublisherComp FileSystemUploadPublisher;


} // namespace ImtServerGqlPck

