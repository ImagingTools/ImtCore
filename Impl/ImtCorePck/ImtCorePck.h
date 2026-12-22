// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <ibase/TModelObserverCompWrap.h>
#include <icomp/TModelCompWrap.h>
#include <icomp/TMakeComponentWrap.h>

// ImtCore includes
#include <imtbase/TComponentFactoryComp.h>
#include <imtbase/CObjectCollectionComp.h>
#include <imtbase/CDelegatedObjectContainerSupplierComp.h>
#include <imtbase/CMultiStatusManagerComp.h>
#include <imtbase/CStatusManagerComp.h>
#include <imtbase/COptionsListAdapterComp.h>
#include <imtbase/CCollectionInfoAdapterComp.h>
#include <imtbase/CLocalizedHelpPathProviderComp.h>
#include <imtbase/CCompositeObjectPersistenceComp.h>
#include <imtbase/CParamsManagerAdapterComp.h>
#include <imtbase/CCollectionObjectExtractorComp.h>
#include <imtbase/CPluginStatusMonitor.h>
#include <imtbase/CObjectMetaInfoUniquenessValidatorComp.h>
#include <imtbase/CCollectionObjectContext.h>
#include <imtbase/CFileBasedTranslationManagerComp.h>
#include <imtbase/CParamSetSummaryRepresentationControllerComp.h>
#include <imtbase/CTextParamSummaryRepresentationControllerComp.h>
#include <imtbase/CParameterLinkControllerComp.h>
#include <imtbase/CTimeFilterParam.h>
#include <imtbase/CCollectionDataControllerComp.h>
#include <imtbase/CQtResourceLoaderComp.h>
#include <imtbase/CUrlParamComp.h>
#include <imtbase/CMessageFilterComp.h>
#include <imtbase/CLoginBasedEnablerComp.h>
#include <imtbase/CCommandLineParamsAdapterComp.h>
#include <imtbase/CTransactionableUndoManagerComp.h>
#include <imtbase/CSelectionComp.h>
#include <imtbase/CSelectionAdapterComp.h>
#include <imtbase/CSelectionParamAdapterComp.h>
#include <imtbase/CCachedObjectCollectionComp.h>
#include <imtbase/CSelectionIdBinderComp.h>
#include <imtbase/CTableViewParam.h>
#include <imtbase/CModelUpdateBridgeComp.h>
#include <imtbase/CDelegatedUrlParamComp.h>
#include <imtbase/CTextStoredNumericParamComp.h>
#include <imtbase/CThreadSafeTextParamComp.h>
#include <imtbase/CThreadSafeEnableableParamComp.h>
#include <imtbase/CThreadSafeSelectionParamComp.h>
#include <imtbase/CNumericParamSummaryRepresentationControllerComp.h>
#include <imtbase/CSelectionParamSummaryRepresentationControllerComp.h>
#include <imtbase/CComplexCollectionFilter.h>
#include <imtbase/CCollectionFilter.h>
#include <imtbase/CDelegatedParamsSetComp.h>
#include <imtbase/CApplicationInfoControllerComp.h>
#include <imtbase/CApplicationInfoDelegatorComp.h>
#include <imtbase/COrderedObjectCollectionProxyComp.h>
#include <imtbase/CCollectionStorageResolverComp.h>
#include <imtbase/CStorageResolverRegistryComp.h>


/**
	ImtCorePck package
*/
namespace ImtCorePck
{


typedef imtbase::TComponentFactoryComp<iinsp::ISupplier> SupplierFactory;
typedef imtbase::TComponentFactoryComp<iprm::IParamsSet> ParamsSetFactory;
typedef icomp::TModelCompWrap<imtbase::CObjectCollectionComp> ObjectCollection;
typedef icomp::TModelCompWrap<imtbase::CCachedObjectCollectionComp> CachedObjectCollection;
typedef icomp::TModelCompWrap<imtbase::CDelegatedObjectContainerSupplierComp> DelegatedObjectContainerSupplier;
typedef icomp::TModelCompWrap<imtbase::CMultiStatusManagerComp> MultiStatusManager;
typedef icomp::TModelCompWrap<imtbase::CStatusManagerComp> StatusManager;
typedef icomp::TModelCompWrap<imtbase::COptionsListAdapterComp> OptionsListAdapter;
typedef icomp::TModelCompWrap<imtbase::CCollectionInfoAdapterComp> CollectionInfoAdapter;
typedef imtbase::CLocalizedHelpPathProviderComp LocalizedHelpPathProvider;
typedef imtbase::CCompositeObjectPersistenceComp CompositeObjectPersistence;
typedef icomp::TModelCompWrap<imtbase::CParamsManagerAdapterComp> ParamsManagerAdapter;
typedef imtbase::CCollectionObjectExtractorComp CollectionObjectExtractor;
typedef icomp::TModelCompWrap<
			icomp::TMakeComponentWrap<
						imtbase::CPluginStatusMonitor,
						imtbase::IObjectCollection,
						imtbase::IPluginStatusMonitor>> PluginStatusMonitor;
typedef imtbase::CObjectMetaInfoUniquenessValidatorComp ObjectMetaInfoUniquenessValidator;
typedef icomp::TModelCompWrap<
			icomp::TMakeComponentWrap<
						imtbase::CCollectionObjectContext,
						imtbase::ICollectionObjectContext>> CollectionObjectContext;
typedef icomp::TModelCompWrap<imtbase::CFileBasedTranslationManagerComp> FileBasedTranslationManager;
typedef imtbase::CParamSetSummaryRepresentationControllerComp ParamSetSummaryRepresentationController;
typedef imtbase::CNumericParamSummaryRepresentationControllerComp NumericParamSummaryRepresentationController;
typedef imtbase::CTextParamSummaryRepresentationControllerComp TextParamSummaryRepresentationController;
typedef ibase::TModelObserverCompWrap<imtbase::CParameterLinkControllerComp> ParameterLinkController;
typedef icomp::TModelCompWrap<
			icomp::TMakeComponentWrap<
						imtbase::CTimeFilterParam,
						imtbase::ITimeFilterParam,
						iser::ISerializable>> TimeFilterParam;
typedef imtbase::CCollectionDataControllerComp CollectionDataController;
typedef imtbase::CQtResourceLoaderComp QtResourceLoaderComp;
typedef icomp::TModelCompWrap<imtbase::CUrlParamComp> UrlParam;
typedef imtbase::CMessageFilterComp MessageFilter;
typedef icomp::TModelCompWrap<imtbase::CLoginBasedEnablerComp> LoginBasedEnabler;
typedef icomp::TModelCompWrap<imtbase::CCommandLineParamsAdapterComp> CommandLineParamsAdapter;
typedef ibase::TModelObserverCompWrap<icomp::TModelCompWrap<imtbase::CTransactionableUndoManagerComp>> TransactionableUndoManager;
typedef icomp::TModelCompWrap<imtbase::CSelectionComp> Selection;
typedef icomp::TModelCompWrap<imtbase::CSelectionAdapterComp> SelectionAdapter;
typedef icomp::TModelCompWrap<imtbase::CSelectionParamAdapterComp> SelectionParamAdapter;
typedef icomp::TModelCompWrap<imtbase::CSelectionIdBinderComp> SelectionIdBinder;
typedef icomp::TModelCompWrap<
			icomp::TMakeComponentWrap<
						imtbase::CTableViewParam,
						imtbase::ITableViewParam,
						iser::ISerializable>> TableViewParam;
typedef ibase::TModelObserverCompWrap<imtbase::CModelUpdateBridgeComp> ModelUpdateBridge;
typedef icomp::TModelCompWrap<imtbase::CDelegatedUrlParamComp> DelegatedUrlParam;
typedef icomp::TModelCompWrap<imtbase::CTextStoredNumericParamComp> TextStoredNumericParam;
typedef icomp::TModelCompWrap<imtbase::CThreadSafeTextParamComp> ThreadSafeTextParam;
typedef icomp::TModelCompWrap<imtbase::CThreadSafeEnableableParamComp> ThreadSafeEnableableParam;
typedef icomp::TModelCompWrap<imtbase::CThreadSafeSelectionParamComp> ThreadSafeSelectionParam;
typedef imtbase::CSelectionParamSummaryRepresentationControllerComp SelectionParamSummaryRepresentationController;
typedef icomp::TModelCompWrap<icomp::TMakeComponentWrap<imtbase::CComplexCollectionFilter, imtbase::IComplexCollectionFilter, iser::ISerializable>> ComplexCollectionFilter;
typedef icomp::TModelCompWrap<icomp::TMakeComponentWrap<imtbase::CCollectionFilter, imtbase::ICollectionFilter, iser::ISerializable>> CollectionFilter;
typedef icomp::TModelCompWrap<imtbase::CDelegatedParamsSetComp> DelegatedParamsSet;
typedef icomp::TModelCompWrap<imtbase::CApplicationInfoControllerComp> ApplicationInfoController;
typedef imtbase::CApplicationInfoDelegatorComp ApplicationInfoDelegator;
typedef icomp::TModelCompWrap<imtbase::COrderedObjectCollectionProxyComp> OrderedObjectCollectionProxy;
using CollectionStorageResolver		= imtbase::CCollectionStorageResolverComp;
using StorageResolverRegistry		= imtbase::CStorageResolverRegistryComp;


} // namespace ImtCorePck


