// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtservergql/CObjectCollectionControllerCompBase.h>

// std includes
#include <cmath>
#include <map>
#include <memory>

// Qt includes
#include <QtCore/QFile>
#include <QtCore/QRecursiveMutex>
#include <QtCore/QSet>
#include <QtCore/QUuid>
#include <QtCore/QTemporaryDir>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QDateTime>

// ACF includes
#include <ilog/CMessageContainer.h>
#include <iprm/CTextParam.h>
#include <iprm/CIdParam.h>
#include <iprm/CEnableableParam.h>
#include <istd/TDelPtr.h>
#include <istd/TSingleFactory.h>
#include <iser/CJsonMemWriteArchive.h>
#include <iser/CJsonMemReadArchive.h>
#include <iprm/TParamsPtr.h>
#include <iqt/iqt.h>

// ImtCore includes
#include <imtbase/imtbase.h>
#include <imtbase/CSearchResults.h>
#include <imtbase/IIdentifiable.h>
#include <imtbase/CCollectionFilter.h>
#include <imtbase/CComplexCollectionFilter.h>
#include <imtbase/IObjectCollectionIterator.h>
#include <imtbase/COperationContext.h>
#include <imtbase/CTimeFilterParam.h>
#include <imtbase/CObjectCollection.h>
#include <imtbase/COperationDescription.h>
#include <imtcol/imtcol.h>
#include <imtbase/IRevisionController.h>
#include <imtbase/IRevisionStateProvider.h>
#include <imtauth/CUserInfo.h>
#include <imtauth/imtauth.h>
#include <imtlic/IProductInfo.h>
#include <imtgql/imtgql.h>
#include <imtgql/IGqlRequestProvider.h>
#include <imtcol/CComplexCollectionFilterRepresentationController.h>
#include <imtcol/CDocumentCollectionFilterRepresentationController.h>
#include <imtcol/CDocumentCollectionFilter.h>
#include <imtauthgql/imtauthgql.h>
#include <imtauthgql/TenantAccess.h>
#include <imtservergql/DocumentSharing.h>
#include <imtauth/CDocumentShareInfo.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/ComplexCollectionFilter.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/DocumentCollectionFilter.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/ImtCollection.h>


namespace imtservergql
{


// static helpers

[[nodiscard]] static imtauth::DocumentShares SelectSharesByOwner(
			const imtauth::DocumentShares& shares,
			const QByteArray& ownerTenantId)
{
	imtauth::DocumentShares retVal;
	for (const imtauth::IDocumentShareInfoSharedPtr& sharePtr : shares){
		if (sharePtr.IsValid() && sharePtr->GetOwnerTenantId() == ownerTenantId){
			retVal.append(sharePtr);
		}
	}

	return retVal;
}


[[nodiscard]] static QByteArrayList UniqueIds(const QByteArrayList& ids)
{
	QByteArrayList retVal;
	QSet<QByteArray> seenIds;
	for (const QByteArray& id : ids){
		if (!id.isEmpty() && !seenIds.contains(id)){
			seenIds.insert(id);
			retVal.append(id);
		}
	}

	return retVal;
}


/**
	Held from the checks of a new or changed object until it is written: two requests at once must not both find the same
	number free. It belongs to the collection and not to the controller, each thread of the server has its own controllers.
*/
[[nodiscard]] static QRecursiveMutex& GetWriteMutex(const QByteArray& collectionId)
{
	static QMutex mapMutex;
	static std::map<QByteArray, std::unique_ptr<QRecursiveMutex>> writeMutexes;

	QMutexLocker locker(&mapMutex);

	std::unique_ptr<QRecursiveMutex>& mutexPtr = writeMutexes[collectionId];
	if (mutexPtr == nullptr){
		mutexPtr = std::make_unique<QRecursiveMutex>();
	}

	return *mutexPtr;
}


// The commands of the collection schema are answered by their own handlers, whatever fields they ask for
[[nodiscard]] static bool IsCollectionSchemaCommand(const QByteArray& commandId)
{
	static const QSet<QByteArray> commandIds = {
		sdl::V1_0::imtbase::CGetObjectVisualStatusGqlRequest::GetCommandId(),
		sdl::V1_0::imtbase::CGetObjectTypeIdGqlRequest::GetCommandId(),
		sdl::V1_0::imtbase::CGetElementsCountGqlRequest::GetCommandId(),
		sdl::V1_0::imtbase::CGetElementIdsGqlRequest::GetCommandId(),
		sdl::V1_0::imtbase::CGetCollectionHeadersGqlRequest::GetCommandId(),
		sdl::V1_0::imtbase::CExportObjectGqlRequest::GetCommandId(),
		sdl::V1_0::imtbase::CGetObjectDataGqlRequest::GetCommandId(),
		sdl::V1_0::imtbase::CGetDataMetaInfoGqlRequest::GetCommandId(),
		sdl::V1_0::imtbase::CGetElementInfoGqlRequest::GetCommandId(),
		sdl::V1_0::imtbase::CGetElementMetaInfoGqlRequest::GetCommandId(),
		sdl::V1_0::imtbase::CGetDocumentAccessGqlRequest::GetCommandId(),
		sdl::V1_0::imtbase::CGetDocumentSharesGqlRequest::GetCommandId(),
		sdl::V1_0::imtbase::CGetDocumentShareTargetsGqlRequest::GetCommandId(),
		sdl::V1_0::imtbase::CDuplicateElementsGqlRequest::GetCommandId(),
		sdl::V1_0::imtbase::CRemoveElementsGqlRequest::GetCommandId(),
		sdl::V1_0::imtbase::CRemoveElementSetGqlRequest::GetCommandId(),
		sdl::V1_0::imtbase::CRestoreObjectsGqlRequest::GetCommandId(),
		sdl::V1_0::imtbase::CRestoreObjectSetGqlRequest::GetCommandId(),
		sdl::V1_0::imtbase::CSetObjectNameGqlRequest::GetCommandId(),
		sdl::V1_0::imtbase::CSetObjectDescriptionGqlRequest::GetCommandId(),
		sdl::V1_0::imtbase::CImportObjectGqlRequest::GetCommandId(),
		sdl::V1_0::imtbase::CInsertNewObjectGqlRequest::GetCommandId(),
		sdl::V1_0::imtbase::CSetObjectDataGqlRequest::GetCommandId(),
		sdl::V1_0::imtbase::CCreateSubCollectionGqlRequest::GetCommandId(),
		sdl::V1_0::imtbase::CShareDocumentsGqlRequest::GetCommandId(),
		sdl::V1_0::imtbase::CRevokeDocumentSharesGqlRequest::GetCommandId(),
		sdl::V1_0::imtbase::CTransferDocumentsGqlRequest::GetCommandId()
	};

	return commandIds.contains(commandId);
}

/**
	Returns the storage type ID of the value stored in the \c var.
*/
[[nodiscard]] static QByteArray GetTypeIdOfVariant(const QVariant& var)
{
	static const QHash<int, QByteArray> typeIdMap = {
		{ QMetaType::Void,                   QByteArrayLiteral("Void")                },
		{ QMetaType::Bool,                   QByteArrayLiteral("Bool")                },
		{ QMetaType::Int,                    QByteArrayLiteral("Int")                 },
		{ QMetaType::UInt,                   QByteArrayLiteral("UInt")                },
		{ QMetaType::Double,                 QByteArrayLiteral("Double")              },
		{ QMetaType::QChar,                  QByteArrayLiteral("Char")                },
		{ QMetaType::Char,                   QByteArrayLiteral("Char")                },
		{ QMetaType::Char16,                 QByteArrayLiteral("Char16")              },
		{ QMetaType::Char32,                 QByteArrayLiteral("Char32")              },
		{ QMetaType::SChar,                  QByteArrayLiteral("SChar")               },
		{ QMetaType::QString,               QByteArrayLiteral("String")               },
		{ QMetaType::QByteArray,            QByteArrayLiteral("ByteArray")            },
		{ QMetaType::Nullptr,               QByteArrayLiteral("Null")                 },
		{ QMetaType::VoidStar,              QByteArrayLiteral("Void*")                },
		{ QMetaType::Long,                  QByteArrayLiteral("Long")                 },
		{ QMetaType::LongLong,              QByteArrayLiteral("LongLong")             },
		{ QMetaType::Short,                 QByteArrayLiteral("Short")                },
		{ QMetaType::ULong,                 QByteArrayLiteral("ULong")                },
		{ QMetaType::ULongLong,             QByteArrayLiteral("ULongLong")            },
		{ QMetaType::UShort,                QByteArrayLiteral("UShort")               },
		{ QMetaType::UChar,                 QByteArrayLiteral("UChar")                },
		{ QMetaType::Float,                 QByteArrayLiteral("Float")                },
		{ QMetaType::Float16,               QByteArrayLiteral("Float16")              },
		{ QMetaType::QDate,                 QByteArrayLiteral("Date")                 },
		{ QMetaType::QSize,                 QByteArrayLiteral("Size")                 },
		{ QMetaType::QSizeF,                QByteArrayLiteral("Size")                 },
		{ QMetaType::QTime,                 QByteArrayLiteral("Time")                 },
		{ QMetaType::QVariantList,          QByteArrayLiteral("VariantList")          },
		{ QMetaType::QPolygon,              QByteArrayLiteral("Polygon")              },
		{ QMetaType::QPolygonF,             QByteArrayLiteral("Polygon")              },
		{ QMetaType::QColor,                QByteArrayLiteral("Color")                },
		{ QMetaType::QColorSpace,           QByteArrayLiteral("ColorSpace")           },
		{ QMetaType::QRect,                 QByteArrayLiteral("Rect")                 },
		{ QMetaType::QRectF,                QByteArrayLiteral("Rect")                 },
		{ QMetaType::QLine,                 QByteArrayLiteral("Line")                 },
		{ QMetaType::QLineF,                QByteArrayLiteral("Line")                 },
		{ QMetaType::QStringList,           QByteArrayLiteral("StringList")           },
		{ QMetaType::QVariantMap,           QByteArrayLiteral("VariantMap")           },
		{ QMetaType::QVariantHash,          QByteArrayLiteral("VariantHash")          },
		{ QMetaType::QVariantPair,          QByteArrayLiteral("VariantPair")          },
		{ QMetaType::QIcon,                 QByteArrayLiteral("Icon")                 },
		{ QMetaType::QPen,                  QByteArrayLiteral("Pen")                  },
		{ QMetaType::QPoint,                QByteArrayLiteral("Point")                },
		{ QMetaType::QPointF,               QByteArrayLiteral("Point")                },
		{ QMetaType::QUrl,                  QByteArrayLiteral("Url")                  },
		{ QMetaType::QRegularExpression,    QByteArrayLiteral("RegExp")               },
		{ QMetaType::QDateTime,             QByteArrayLiteral("DateTime")             },
		{ QMetaType::QPalette,              QByteArrayLiteral("Palette")              },
		{ QMetaType::QFont,                 QByteArrayLiteral("Font")                 },
		{ QMetaType::QBrush,                QByteArrayLiteral("Brush")                },
		{ QMetaType::QRegion,               QByteArrayLiteral("Region")               },
		{ QMetaType::QBitArray,             QByteArrayLiteral("BitArray")             },
		{ QMetaType::QImage,                QByteArrayLiteral("Image")                },
		{ QMetaType::QKeySequence,          QByteArrayLiteral("KeySeq")               },
		{ QMetaType::QSizePolicy,           QByteArrayLiteral("SizePolicy")           },
		{ QMetaType::QPixmap,               QByteArrayLiteral("Pixmap")               },
		{ QMetaType::QLocale,               QByteArrayLiteral("Locale")               },
		{ QMetaType::QBitmap,               QByteArrayLiteral("Bitmap")               },
		{ QMetaType::QTransform,            QByteArrayLiteral("Transform")            },
		{ QMetaType::QMatrix4x4,            QByteArrayLiteral("Matrix4x4")            },
		{ QMetaType::QVector2D,             QByteArrayLiteral("Vector2D")             },
		{ QMetaType::QVector3D,             QByteArrayLiteral("Vector3D")             },
		{ QMetaType::QVector4D,             QByteArrayLiteral("Vector4D")             },
		{ QMetaType::QQuaternion,           QByteArrayLiteral("Quaternion")           },
		{ QMetaType::QEasingCurve,          QByteArrayLiteral("EasingCurve")          },
		{ QMetaType::QJsonValue,            QByteArrayLiteral("JsonValue")            },
		{ QMetaType::QJsonObject,           QByteArrayLiteral("JsonObject")           },
		{ QMetaType::QJsonArray,            QByteArrayLiteral("JsonArray")            },
		{ QMetaType::QJsonDocument,         QByteArrayLiteral("JsonDocument")         },
		{ QMetaType::QCborValue,            QByteArrayLiteral("CborValue")            },
		{ QMetaType::QCborArray,            QByteArrayLiteral("CborArray")            },
		{ QMetaType::QCborMap,              QByteArrayLiteral("CborMap")              },
		{ QMetaType::QCborSimpleType,       QByteArrayLiteral("CborSimpleType")       },
		{ QMetaType::QModelIndex,           QByteArrayLiteral("ModelIndex")           },
		{ QMetaType::QPersistentModelIndex, QByteArrayLiteral("PersistentModelIndex") },
		{ QMetaType::QUuid,                 QByteArrayLiteral("Uuid")                 },
		{ QMetaType::QByteArrayList,        QByteArrayLiteral("ByteArrayList")        },
		{ QMetaType::QVariant,              QByteArrayLiteral("Variant")              },
	};

	const auto it = typeIdMap.constFind(var.typeId());
	if (it != typeIdMap.constEnd()) {
		return it.value();
	}
	return var.typeName();
}


/**
	The complex filter of the request joins the one the access filters (SetAdditionalFilters) may have set before:
	a parameters set keeps its first parameter. The restriction stays a nested expression, so the OR-logic of the
	request cannot widen it. False when there is no such filter.
*/
static bool MergeIntoAccessFilter(iprm::CParamsSet& filterParams, const imtbase::CComplexCollectionFilter& requestFilter)
{
	imtbase::CComplexCollectionFilter* accessFilterPtr = dynamic_cast<imtbase::CComplexCollectionFilter*>(filterParams.GetEditableParameter(QByteArrayLiteral("ComplexFilter")));
	if (accessFilterPtr == nullptr){
		return false;
	}

	const imtbase::IComplexCollectionFilter::FilterExpression accessExpression = accessFilterPtr->GetFilterExpression();
	const imtbase::IComplexCollectionFilter::FilterExpression& requestExpression = requestFilter.GetFilterExpression();

	imtbase::CComplexCollectionFilter mergedFilter;
	mergedFilter.CopyFrom(requestFilter);
	if (!accessExpression.fieldFilters.isEmpty() || !accessExpression.filterExpressions.isEmpty()){
		imtbase::IComplexCollectionFilter::FilterExpression combinedExpression;
		combinedExpression.logicalOperation = imtbase::IComplexCollectionFilter::LO_AND;
		combinedExpression.filterExpressions << accessExpression;
		if (!requestExpression.fieldFilters.isEmpty() || !requestExpression.filterExpressions.isEmpty()){
			combinedExpression.filterExpressions << requestExpression;
		}

		mergedFilter.SetFilterExpression(combinedExpression);
	}

	return accessFilterPtr->CopyFrom(mergedFilter);
}


// public methods

QMap<int, QByteArray> CObjectCollectionControllerCompBase::GetSupportedCommandIds() const
{
	static QMap<int, QByteArray> retVal;

	return retVal;
}


// reimplemented (ISearchController)

QByteArray CObjectCollectionControllerCompBase::GetControllerId() const
{
	if (m_collectionIdAttrPtr.IsValid()){
		return *m_collectionIdAttrPtr;
	}

	return QByteArray();
}


QString CObjectCollectionControllerCompBase::GetControllerName() const
{
	if (m_collectionNameAttrPtr.IsValid()){
		return *m_collectionNameAttrPtr;
	}

	return QString();
}


void CObjectCollectionControllerCompBase::BuildSearchComplexFilter(const QString& text, sdl::V1_0::imtbase::CComplexCollectionFilter& outFilter) const
{
	if (!m_headersProviderCompPtr.IsValid()){
		return;
	}

	typename imtcol::ICollectionHeadersProvider::HeaderIds headerIds = m_headersProviderCompPtr->GetHeaderIds();

	sdl::V1_0::imtbase::CGroupFilter groupFilter;
	groupFilter.logicalOperation = sdl::V1_0::imtbase::LogicalOperation::Or;

	QList<sdl::V1_0::imtbase::FieldFilterUnion> fieldList;
	for (const QByteArray& headerId : headerIds){
		typename imtcol::ICollectionHeadersProvider::HeaderInfo headerInfo;
		if (m_headersProviderCompPtr->GetHeaderInfo(headerId, headerInfo)){
			if (headerInfo.filterable){
				sdl::V1_0::imtbase::CFieldFilter fieldFilter;
				fieldFilter.fieldId = headerInfo.headerId;
				fieldFilter.filterValue = text;
				fieldFilter.filterValueType = sdl::V1_0::imtbase::ValueType::String;

				imtsdl::TElementList<sdl::V1_0::imtbase::FilterOperation> filterOperations;
				filterOperations << sdl::V1_0::imtbase::FilterOperation::Contains;
				fieldFilter.filterOperations = filterOperations;

				fieldList << sdl::V1_0::imtbase::FieldFilterUnion(fieldFilter);
			}
		}
	}

	groupFilter.fieldFilters.Emplace().FromList(fieldList);
	outFilter.fieldsFilter = groupFilter;
}

int CObjectCollectionControllerCompBase::GetMatchCount(const QString& text) const
{
	if (!m_headersProviderCompPtr.IsValid()){
		return 0;
	}

	QMap<int, QByteArray> commandIds = GetSupportedCommandIds();
	QByteArray listCommandId = commandIds.value(OT_LIST);
	if (listCommandId.isEmpty()){
		return 0;
	}

	imtgql::CGqlRequest gqlRequest(imtgql::IGqlRequest::RT_QUERY, listCommandId);

	// copy minimal context if available
	imtgql::IGqlRequestProvider* gqlRequestProviderPtr = QueryInterface<imtgql::IGqlRequestProvider>(const_cast<CObjectCollectionControllerCompBase*>(this));
	if (gqlRequestProviderPtr != nullptr){
		const imtgql::IGqlRequest* gqlRequestPtr = gqlRequestProviderPtr->GetGqlRequest();
		if (gqlRequestPtr != nullptr){
			istd::TUniqueInterfacePtr<imtgql::IGqlContext> gqlContextPtr;
			gqlContextPtr.MoveCastedPtr(gqlRequestPtr->GetRequestContext()->CloneMe());
			if (gqlContextPtr.IsValid()){
				gqlRequest.SetGqlContext(gqlContextPtr.PopInterfacePtr());
				SetSearchHeaders(gqlRequest);
			}
		}
	}

	QString errorMessage;
	bool ok = CheckPermissions(gqlRequest, errorMessage);
	if (!ok){
		return 0;
	}

	sdl::V1_0::imtbase::CComplexCollectionFilter complexFilter;
	BuildSearchComplexFilter(text, complexFilter);

	imtgql::CGqlParamObject input;
	imtgql::CGqlParamObject viewParams;
	viewParams.InsertParam("offset", 0);
	viewParams.InsertParam("count", 0);

	imtgql::CGqlParamObject complexFilterGqlOblect;
	if (complexFilter.WriteToGraphQlObject(complexFilterGqlOblect)){
		viewParams.InsertParam("filterModel", complexFilterGqlOblect);
	}

	input.InsertParam("viewParams", viewParams);
	gqlRequest.AddParam("input", input);

	QJsonObject resultObj = GetElementsCount(gqlRequest, errorMessage);
	if (resultObj.isEmpty()){
		return 0;
	}

	QJsonObject dataObj = resultObj.value(QStringLiteral("data")).toObject();
	int cnt = dataObj.value(QStringLiteral("itemsCount")).toInt();
	return cnt;
}

const imtbase::ISearchResults* CObjectCollectionControllerCompBase::Search(
	const QString& text, int offset, int count) const
{
	if (!m_headersProviderCompPtr.IsValid()){
		return nullptr;
	}

	QMap<int, QByteArray> commandIds = GetSupportedCommandIds();
	QByteArray listCommandId = commandIds.value(OT_LIST);
	if (listCommandId.isEmpty()){
		Q_ASSERT(false);
		return nullptr;
	}

	imtgql::CGqlRequest gqlRequest(imtgql::IGqlRequest::RT_QUERY, listCommandId);

	imtgql::IGqlRequestProvider* gqlRequestProviderPtr = QueryInterface<imtgql::IGqlRequestProvider>(const_cast<CObjectCollectionControllerCompBase*>(this));
	if (gqlRequestProviderPtr != nullptr){
		const imtgql::IGqlRequest* gqlRequestPtr = gqlRequestProviderPtr->GetGqlRequest();
		if (gqlRequestPtr != nullptr){
			istd::TUniqueInterfacePtr<imtgql::IGqlContext> gqlContextPtr;
			gqlContextPtr.MoveCastedPtr(gqlRequestPtr->GetRequestContext()->CloneMe());
			if (!gqlContextPtr.IsValid()){
				return nullptr;
			}

			gqlRequest.SetGqlContext(gqlContextPtr.PopInterfacePtr());
			SetSearchHeaders(gqlRequest);
		}
	}

	QString errorMessage;
	bool ok = CheckPermissions(gqlRequest, errorMessage);
	if (!ok){
		return nullptr;
	}

	sdl::V1_0::imtbase::CComplexCollectionFilter complexFilter;
	BuildSearchComplexFilter(text, complexFilter);

	imtgql::CGqlParamObject input;
	imtgql::CGqlParamObject viewParams;
	viewParams.InsertParam("offset", offset);
	int effCount = (count > 0 ? count : 30);
	viewParams.InsertParam("count", effCount);

	imtgql::CGqlParamObject complexFilterGqlOblect;
	if (complexFilter.WriteToGraphQlObject(complexFilterGqlOblect)){
		viewParams.InsertParam("filterModel", complexFilterGqlOblect);
	}

	input.InsertParam("viewParams", viewParams);
	gqlRequest.AddParam("input", input);

	imtgql::CGqlFieldObject items;
	items.InsertField("id");
	items.InsertField("name");
	items.InsertField("typeId");
	items.InsertField("description");
	gqlRequest.AddField("items", items);

	QJsonObject resultObj = GetObjectListFromRequest(gqlRequest, errorMessage);
	if (resultObj.isEmpty()){
		return nullptr;
	}

	QJsonObject dataObj = resultObj.value(QStringLiteral("data")).toObject();
	if (dataObj.isEmpty()){
		return nullptr;
	}

	QJsonArray itemsArray = dataObj.value(QStringLiteral("items")).toArray();

	imtbase::CSearchResults* searchResultsPtr = new imtbase::CSearchResults();
	for (int i = 0; i < itemsArray.count(); i++){
		QJsonObject itemObj = itemsArray.at(i).toObject();
		imtbase::ISearchResults::SearchResult searchResult;

		searchResult.contextId = itemObj.value(QStringLiteral("id")).toString().toUtf8();
		searchResult.resultName = itemObj.value(QStringLiteral("name")).toString();
		searchResult.resultDescription = itemObj.value(QStringLiteral("description")).toString();
		searchResult.contextTypeId = itemObj.value(QStringLiteral("typeId")).toString().toUtf8();

		QUrl url;
		url.setScheme("applink");

		url.setPath(*m_collectionIdAttrPtr + "/" + searchResult.contextTypeId + "/" + searchResult.contextId);
		searchResult.url = url;

		searchResultsPtr->AddSearchResult(searchResult);
	}

	return searchResultsPtr;
}


// reimplemented (icomp::CComponentBase)

void CObjectCollectionControllerCompBase::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	// for object collection thread running
	if (!m_objectCollectionCompPtr.EnsureInitialized()){
		qDebug() << "Invalid object collection component";
	}

	int count = m_replaceableFieldsAttrPtr.GetCount();
	count = qMax(count, m_replacementFieldsAttrPtr.GetCount());

	for (int i = 0; i < count; i++){
		QByteArray replaceableField = m_replaceableFieldsAttrPtr[i];
		QByteArray replacementField = m_replacementFieldsAttrPtr[i];
		if (!replaceableField.isEmpty() && ! replacementField.isEmpty()){
			m_fieldReplacementMap[replaceableField] = replacementField;
		}
	}

	RegisterFilterToSelectionParams(m_documentCollectionFilter, m_documentFilterRepresentationController);
	RegisterFilterToSelectionParams(m_complexCollectionFilter, m_complexCollectionFilterRepresentationController);
	RegisterFilterToSelectionParams(m_objectIdFilter, m_objectIdFilterRepresentationController);

	const QStringList accessSettingErrors = GetAccessSettingErrors();
	for (const QString& error : accessSettingErrors){
		SendCriticalMessage(0, error, "CObjectCollectionControllerCompBase");
	}
}


// reimplemented (sdl::V1_0::imtbase::CImtCollectionGqlHandlerCompBase)

sdl::V1_0::imtbase::CDuplicateElementsPayload CObjectCollectionControllerCompBase::OnDuplicateElements(
			const sdl::V1_0::imtbase::CDuplicateElementsGqlRequest& duplicateElementsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CDuplicateElementsPayload response;

	if (!m_objectCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'ObjectCollection' was not set", "CObjectCollectionControllerCompBase");
		return response;
	}

	sdl::V1_0::imtbase::DuplicateElementsRequestArguments arguments = duplicateElementsRequest.GetRequestedArguments();
	QByteArrayList elementIds;
	if (arguments.input->elementIds.HasValue()){
		elementIds = arguments.input->elementIds->ToList();
	}

	QString name;
	if (arguments.input->name.HasValue()){
		name = *arguments.input->name;
	}

	if (elementIds.isEmpty()){
		errorMessage = QStringLiteral("Unable to duplicate elements. Error: Element-IDs is empty");
		return response;
	}

	if (!CheckObjectAccess(gqlRequest, elementIds, imtauth::IDocumentShareInfo::DAL_VIEW, errorMessage)){
		return response;
	}

	response.success = false;

	// A copy is a new object: validate each source snapshot before inserting anything.
	QHash<QByteArray, imtbase::IObjectCollection::DataPtr> sourceObjects;
	for (const QByteArray& elementId : elementIds){
		if (!sourceObjects.contains(elementId)){
			imtbase::IObjectCollection::DataPtr dataPtr;
			if (!m_objectCollectionCompPtr->GetObjectData(elementId, dataPtr)){
				dataPtr = imtbase::IObjectCollection::DataPtr();
			}
			sourceObjects.insert(elementId, dataPtr);
		}

		const auto& dataPtr = sourceObjects.constFind(elementId).value();
		if (dataPtr.IsValid() && !CheckObjectData(gqlRequest, QByteArray(), *dataPtr.GetPtr(), errorMessage)){
			return response;
		}
	}

	istd::CChangeGroup changeGroup(m_objectCollectionCompPtr.GetPtr());

	const int count = imtbase::narrow_cast<int>(elementIds.size());
	int copiedCount = 0;
	for (const QByteArray& elementId : elementIds){
		const auto& dataPtr = sourceObjects.constFind(elementId).value();
		if (dataPtr.IsValid()){
			istd::IChangeableUniquePtr clonedObjectPtr = dataPtr->CloneMe();
			if (clonedObjectPtr.IsValid()){
				QString duplicateName;
				QByteArray typeId = m_objectCollectionCompPtr->GetObjectTypeId(elementId);

				if (count == 1){
					duplicateName = name;
				}
				else{
					QString elementName = m_objectCollectionCompPtr->GetElementInfo(elementId, imtbase::ICollectionInfo::EIT_NAME).toString();
					duplicateName = elementName + " Copy";
				}

				const QByteArray duplicateId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
				istd::TDelPtr<imtbase::IOperationContext> operationContextPtr(CreateInsertOperationContext(gqlRequest, duplicateId, clonedObjectPtr.GetPtr()));
				if (!m_objectCollectionCompPtr->InsertNewObject(typeId, duplicateName, "", clonedObjectPtr.GetPtr(), duplicateId, nullptr, nullptr, operationContextPtr.GetPtr()).isEmpty()){
					++copiedCount;
				}
			}
		}
	}

	response.success = copiedCount == count;
	if (copiedCount != count){
		SendWarningMessage(0, QStringLiteral("Duplicated %1 of %2 requested objects").arg(copiedCount).arg(count), "CObjectCollectionControllerCompBase");
	}

	return response;
}


sdl::V1_0::imtbase::CVisualStatus CObjectCollectionControllerCompBase::OnGetObjectVisualStatus(
			const sdl::V1_0::imtbase::CGetObjectVisualStatusGqlRequest& getObjectVisualStatusRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CVisualStatus response;

	sdl::V1_0::imtbase::GetObjectVisualStatusRequestArguments arguments = getObjectVisualStatusRequest.GetRequestedArguments();
	QByteArray objectId;
	if (arguments.input->objectId){
		objectId = *arguments.input->objectId;
	}

	QByteArray typeId;
	if (arguments.input->typeId){
		typeId = *arguments.input->typeId;
	}

	if (!CheckObjectAccess(gqlRequest, {objectId}, imtauth::IDocumentShareInfo::DAL_VIEW, errorMessage)){
		return response;
	}

	QString name = m_objectCollectionCompPtr->GetElementInfo(objectId, imtbase::ICollectionInfo::EIT_NAME).toString();
	QString description = m_objectCollectionCompPtr->GetElementInfo(objectId, imtbase::ICollectionInfo::EIT_DESCRIPTION).toString();

	int index = m_objectTypeIdAttrPtr.FindValue(typeId);
	if (index >= 0){
		if (index < m_objectIconPathsAttrPtr.GetCount()){
			response.icon = m_objectIconPathsAttrPtr[index];
		}
	}
	else{
		SendCriticalMessage(0, QStringLiteral("Unknown type-ID provided '%1'").arg(typeId));
	}

	response.objectId = objectId;
	response.text = name;
	response.description = description;

	return response;
}


sdl::V1_0::imtbase::CRemoveElementsPayload CObjectCollectionControllerCompBase::OnRemoveElements(
			const sdl::V1_0::imtbase::CRemoveElementsGqlRequest& removeElementsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CRemoveElementsPayload response;

	sdl::V1_0::imtbase::RemoveElementsRequestArguments arguments = removeElementsRequest.GetRequestedArguments();
	QByteArray collectionId;
	if (arguments.input->collectionId.has_value()){
		collectionId = *arguments.input->collectionId;
	}

	QByteArrayList elementIds;
	if (arguments.input->elementIds.has_value()){
		elementIds = arguments.input->elementIds->ToList();
	}

	if (elementIds.isEmpty()){
		errorMessage = QStringLiteral("Unable to remove elements for collection: '%1'. Error: Element-IDs not provided").arg(collectionId);
		return sdl::V1_0::imtbase::CRemoveElementsPayload();
	}

	if (!CheckObjectAccess(gqlRequest, elementIds, imtauth::IDocumentShareInfo::DAL_OWNER, errorMessage)){
		return sdl::V1_0::imtbase::CRemoveElementsPayload();
	}

	if (!OnBeforeRemoveElements(elementIds, gqlRequest, errorMessage)){
		return sdl::V1_0::imtbase::CRemoveElementsPayload();
	}

	QByteArray typeId = m_objectCollectionCompPtr->GetObjectTypeId(elementIds[0]);

	istd::TDelPtr<imtbase::IOperationContext> operationContextPtr = nullptr;
	if (m_operationContextControllerCompPtr.IsValid()){
		operationContextPtr = m_operationContextControllerCompPtr->CreateOperationContext("Remove", elementIds.toList().join(';'));
	}

	bool ok = m_objectCollectionCompPtr->RemoveElements(elementIds, operationContextPtr.GetPtr());
	if (ok){
		CreateUserActionLog(elementIds[0], typeId, imtauth::IUserRecentAction::s_deleteActionTypeId, gqlRequest);
		OnAfterRemoveElements(elementIds, gqlRequest);
	}

	response.success = ok;

	return response;
}


sdl::V1_0::imtbase::CRemoveElementSetPayload CObjectCollectionControllerCompBase::OnRemoveElementSet(
			const sdl::V1_0::imtbase::CRemoveElementSetGqlRequest& removeElementSetRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CRemoveElementSetPayload response;

	sdl::V1_0::imtbase::RemoveElementSetRequestArguments arguments = removeElementSetRequest.GetRequestedArguments();
	iprm::CParamsSet filterParams;
	if (arguments.input->selectionParams){
		sdl::V1_0::imtbase::CParamsSet paramsSet = *arguments.input->selectionParams;
		if (!GetParamsSetFromRepresentation(paramsSet, filterParams)){
			errorMessage = QStringLiteral("Unable to remove element set for collection '%1'. Error: Selection Params parsing failed").arg(*m_collectionIdAttrPtr);
			return sdl::V1_0::imtbase::CRemoveElementSetPayload();
		}

		// Selection parameters that give no filter do not stand for all objects, also for an organization.
		if (filterParams.GetParamIds().isEmpty()){
			errorMessage = QStringLiteral("Unable to remove element set for collection '%1'. Error: The selection parameters give no filter").arg(*m_collectionIdAttrPtr);

			return sdl::V1_0::imtbase::CRemoveElementSetPayload();
		}
	}

	/**
		The set is selected within what the list of the request shows: the access filters of a list, those of a subclass,
		the tenant and the contract filter included. An organization removes the objects of it that it owns.
	*/
	AddAccessFilters(gqlRequest, imtgql::CGqlParamObject(), filterParams);
	ApplyHeaderFilters(gqlRequest, filterParams);

	iprm::TEditableParamsPtr<imtauth::ITenantFilterParam> tenantFilterPtr(&filterParams, QByteArrayLiteral("TenantFilter"), false);
	if (tenantFilterPtr.IsValid() && !IsAccessCheckBypassed(gqlRequest)){
		tenantFilterPtr->SetMinimumAccessLevel(imtauth::IDocumentShareInfo::DAL_OWNER);
	}

	/**
		The objects are checked as the removal takes them: the active documents of the selection, none for a selection that
		the removal refuses. The selection is refused before the checks, which may already change data.
	*/
	imtcol::CDocumentCollectionFilter setOperationFilter;
	setOperationFilter.AddDocumentState(imtcol::IDocumentCollectionFilter::DS_ACTIVE);
	filterParams.SetEditableParameter(imtcol::IDocumentCollectionFilter::SET_OPERATION_PARAM_ID, &setOperationFilter);

	ilog::CMessageContainer selectionLog;
	const imtbase::ICollectionInfo::Ids selectedIds = m_objectCollectionCompPtr->GetElementIds(0, -1, &filterParams, &selectionLog);
	if (selectionLog.GetWorstCategory() >= istd::IInformationProvider::IC_ERROR){
		errorMessage = QStringLiteral("Unable to remove element set for collection '%1'. Error: The objects of the set could not be selected").arg(*m_collectionIdAttrPtr);

		return sdl::V1_0::imtbase::CRemoveElementSetPayload();
	}

	// A set does not take the system documents, which all organizations read: the superuser removes them by their IDs only
	QSet<QByteArray> systemObjectIds;
	if (!GetSystemObjectIds(selectedIds.toList(), systemObjectIds)){
		errorMessage = QStringLiteral("Unable to remove element set for collection '%1'. Error: The spaces of the objects could not be read").arg(*m_collectionIdAttrPtr);

		return sdl::V1_0::imtbase::CRemoveElementSetPayload();
	}

	imtbase::ICollectionInfo::Ids elementIds;
	for (const QByteArray& selectedId : selectedIds){
		if (!systemObjectIds.contains(selectedId)){
			elementIds.push_back(selectedId);
		}
	}

	if (elementIds.isEmpty() && !systemObjectIds.isEmpty()){
		errorMessage = QStringLiteral("Unable to remove element set for collection '%1'. Error: The set holds system documents only, they are not removed as a set").arg(*m_collectionIdAttrPtr);

		return sdl::V1_0::imtbase::CRemoveElementSetPayload();
	}

	if (!OnBeforeRemoveElements(elementIds, gqlRequest, errorMessage)){
		return sdl::V1_0::imtbase::CRemoveElementSetPayload();
	}

	QByteArray typeId;
	if (!elementIds.isEmpty()){
		typeId = m_objectCollectionCompPtr->GetObjectTypeId(elementIds[0]);
	}

	istd::TDelPtr<imtbase::IOperationContext> operationContextPtr = nullptr;
	if (m_operationContextControllerCompPtr.IsValid()){
		operationContextPtr = m_operationContextControllerCompPtr->CreateOperationContext("Remove", elementIds.toList().join(';'));
	}

	// The removal takes the checked objects only, also when the objects of the selection changed after the checks.
	imtcol::CObjectIdFilter checkedIdFilter;
	checkedIdFilter.SetObjectIds(elementIds);

	iprm::CParamsSet removalParams;
	removalParams.SetSlaveSet(&filterParams);
	removalParams.SetEditableParameter(imtcol::IObjectIdFilter::PARAM_ID, &checkedIdFilter);

	const bool ok = elementIds.isEmpty() || m_objectCollectionCompPtr->RemoveElementSet(&removalParams, operationContextPtr.GetPtr());
	if (ok){
		if (!elementIds.isEmpty()){
			CreateUserActionLog(elementIds[0], typeId, imtauth::IUserRecentAction::s_deleteActionTypeId, gqlRequest);
		}
		OnAfterRemoveElements(elementIds, gqlRequest);
	}

	response.success = ok;

	return response;
}


sdl::V1_0::imtbase::CRestoreObjectsPayload CObjectCollectionControllerCompBase::OnRestoreObjects(
			const sdl::V1_0::imtbase::CRestoreObjectsGqlRequest& restoreObjectsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CRestoreObjectsPayload response;

	sdl::V1_0::imtbase::RestoreObjectsRequestArguments arguments = restoreObjectsRequest.GetRequestedArguments();
	QByteArrayList objectIds;
	if (arguments.input->objectIds){
		objectIds = arguments.input->objectIds->ToList();
	}

	QSet<QByteArray> systemObjectIds;
	if (!GetSystemObjectIds(objectIds, systemObjectIds)){
		errorMessage = QStringLiteral("Unable to restore objects for collection '%1'. Error: The spaces of the objects could not be read").arg(*m_collectionIdAttrPtr);

		return response;
	}

	// The check selects active documents only, so it does not find a removed system document that the superuser may restore
	QByteArrayList checkedIds = objectIds;
	if (GetSystemDocumentsAccessLevel(gqlRequest) >= imtauth::IDocumentShareInfo::DAL_EDIT){
		checkedIds.removeIf([&systemObjectIds](const QByteArray& objectId){
			return systemObjectIds.contains(objectId);
		});
	}

	if (!CheckObjectAccess(gqlRequest, checkedIds, imtauth::IDocumentShareInfo::DAL_EDIT, errorMessage)){
		return response;
	}

	istd::TDelPtr<imtbase::IOperationContext> operationContextPtr = nullptr;
	if (m_operationContextControllerCompPtr.IsValid()){
		operationContextPtr = m_operationContextControllerCompPtr->CreateOperationContext("Restore", objectIds.toList().join(';'));
	}

	response.success = m_objectCollectionCompPtr->RestoreObjects(imtbase::ICollectionInfo::Ids(objectIds.constBegin(), objectIds.constEnd()), operationContextPtr.GetPtr());

	return response;
}


sdl::V1_0::imtbase::CRestoreObjectSetPayload CObjectCollectionControllerCompBase::OnRestoreObjectSet(
			const sdl::V1_0::imtbase::CRestoreObjectSetGqlRequest& restoreObjectSetRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CRestoreObjectSetPayload response;

	/**
		The storage restores a set without regard to the organization, and a disabled object keeps no binding to its
		organization, so the objects of an organization cannot be told from the others. Only a system document keeps its binding.
	*/
	const std::unique_ptr<imtauth::CTenantFilterParam> tenantFilterPtr(CreateTenantFilterParam(gqlRequest));
	if (tenantFilterPtr != nullptr && !IsAccessCheckBypassed(gqlRequest)){
		errorMessage = QStringLiteral("Unable to restore object set for collection '%1'. Error: An organization may not restore a set of objects").arg(*m_collectionIdAttrPtr);

		return sdl::V1_0::imtbase::CRestoreObjectSetPayload();
	}

	sdl::V1_0::imtbase::RestoreObjectSetRequestArguments arguments = restoreObjectSetRequest.GetRequestedArguments();
	iprm::CParamsSet filterParams;
	if (arguments.input->selectionParams){
		sdl::V1_0::imtbase::CParamsSet paramsSet = *arguments.input->selectionParams;
		if (!GetParamsSetFromRepresentation(paramsSet, filterParams)){
			errorMessage = QStringLiteral("Unable to restore object set for collection '%1'. Error: Selection Params parsing failed").arg(*m_collectionIdAttrPtr);
			return sdl::V1_0::imtbase::CRestoreObjectSetPayload();
		}

		// Selection parameters that give no filter do not stand for all objects.
		if (filterParams.GetParamIds().isEmpty()){
			errorMessage = QStringLiteral("Unable to restore object set for collection '%1'. Error: The selection parameters give no filter").arg(*m_collectionIdAttrPtr);

			return sdl::V1_0::imtbase::CRestoreObjectSetPayload();
		}
	}

	AddAccessFilters(gqlRequest, imtgql::CGqlParamObject(), filterParams);
	ApplyHeaderFilters(gqlRequest, filterParams);

	// The context names the disabled documents the restore takes, none for a selection that the restore refuses.
	imtcol::CDocumentCollectionFilter setOperationFilter;
	setOperationFilter.AddDocumentState(imtcol::IDocumentCollectionFilter::DS_DISABLED);

	iprm::CParamsSet selectionParams;
	selectionParams.SetSlaveSet(&filterParams);
	selectionParams.SetEditableParameter(imtcol::IDocumentCollectionFilter::SET_OPERATION_PARAM_ID, &setOperationFilter);

	ilog::CMessageContainer selectionLog;
	const imtbase::ICollectionInfo::Ids elementIds = m_objectCollectionCompPtr->GetElementIds(0, -1, &selectionParams, &selectionLog);
	if (selectionLog.GetWorstCategory() >= istd::IInformationProvider::IC_ERROR){
		errorMessage = QStringLiteral("Unable to restore object set for collection '%1'. Error: The objects of the set could not be selected").arg(*m_collectionIdAttrPtr);

		return sdl::V1_0::imtbase::CRestoreObjectSetPayload();
	}

	istd::TDelPtr<imtbase::IOperationContext> operationContextPtr = nullptr;
	if (m_operationContextControllerCompPtr.IsValid()){
		operationContextPtr = m_operationContextControllerCompPtr->CreateOperationContext("Restore", elementIds.toList().join(';'));
	}

	// Only a request without selection parameters and without filters of the server asks for all objects.
	const bool isWholeCollection = !arguments.input->selectionParams && filterParams.GetParamIds().isEmpty();

	response.success = m_objectCollectionCompPtr->RestoreObjectSet(isWholeCollection ? nullptr : &filterParams, operationContextPtr.GetPtr());

	return response;
}


sdl::V1_0::imtbase::CSetObjectNamePayload CObjectCollectionControllerCompBase::OnSetObjectName(
			const sdl::V1_0::imtbase::CSetObjectNameGqlRequest& setObjectNameRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CSetObjectNamePayload response;
	response.success = false;

	sdl::V1_0::imtbase::SetObjectNameRequestArguments arguments = setObjectNameRequest.GetRequestedArguments();
	QByteArray objectId;
	if (arguments.input->objectId){
		objectId = *arguments.input->objectId;
	}

	QString newName;
	if (arguments.input->name){
		newName = *arguments.input->name;
	}

	if (!CheckObjectAccess(gqlRequest, {objectId}, imtauth::IDocumentShareInfo::DAL_EDIT, errorMessage)){
		return sdl::V1_0::imtbase::CSetObjectNamePayload();
	}

	if (!OnBeforeSetObjectName(objectId, newName, gqlRequest, errorMessage)){
		return sdl::V1_0::imtbase::CSetObjectNamePayload();
	}

	QString oldName = m_objectCollectionCompPtr->GetElementInfo(objectId, imtbase::ICollectionInfo::EIT_NAME).toString();

	if (!m_objectCollectionCompPtr->SetElementName(objectId, newName)){
		errorMessage = QStringLiteral("Unable to set name '%1' for element with ID: '%2'").arg(newName, QString::fromUtf8(objectId));
		return sdl::V1_0::imtbase::CSetObjectNamePayload();
	}

	CreateElementAttributeHistoryEntry(objectId, "Rename", "Name", QT_TRANSLATE_NOOP("Attribute", "Name"), oldName, newName);

	OnAfterSetObjectName(objectId, oldName, newName, gqlRequest);

	sdl::V1_0::imtbase::CSetObjectNamePayload retVal;
	retVal = std::move(response);

	retVal.objectId = objectId;
	retVal.name = newName;
	retVal.success = true;

	return retVal;
}


sdl::V1_0::imtbase::CSetObjectDescriptionPayload CObjectCollectionControllerCompBase::OnSetObjectDescription(
			const sdl::V1_0::imtbase::CSetObjectDescriptionGqlRequest& setObjectDescriptionRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CSetObjectDescriptionPayload response;
	response.success = false;

	sdl::V1_0::imtbase::SetObjectDescriptionRequestArguments arguments = setObjectDescriptionRequest.GetRequestedArguments();
	QByteArray objectId;
	if (arguments.input->objectId){
		objectId = *arguments.input->objectId;
	}

	QString description;
	if (arguments.input->description){
		description = *arguments.input->description;
	}

	if (!CheckObjectAccess(gqlRequest, {objectId}, imtauth::IDocumentShareInfo::DAL_EDIT, errorMessage)){
		return sdl::V1_0::imtbase::CSetObjectDescriptionPayload();
	}

	if (!OnBeforeSetObjectDescription(objectId, description, gqlRequest, errorMessage)){
		return sdl::V1_0::imtbase::CSetObjectDescriptionPayload();
	}

	const QString oldDescription = m_objectCollectionCompPtr->GetElementInfo(objectId, imtbase::ICollectionInfo::EIT_DESCRIPTION).toString();

	istd::CChangeGroup changeGroup(m_objectCollectionCompPtr.GetPtr());
	if (!m_objectCollectionCompPtr->SetElementDescription(objectId, description)){
		changeGroup.Reset();

		errorMessage = QStringLiteral("Unable to set description '%1' for element with ID: '%2'").arg(description, QString::fromUtf8(objectId));
		return sdl::V1_0::imtbase::CSetObjectDescriptionPayload();
	}

	if (!IsDescriptionStoredInDocument()){
		CreateElementAttributeHistoryEntry(objectId, "", "Description", QT_TRANSLATE_NOOP("Attribute", "Description"), oldDescription, description);
	}

	OnAfterSetObjectDescription(objectId, description, gqlRequest);

	sdl::V1_0::imtbase::CSetObjectDescriptionPayload retVal;
	retVal = std::move(response);

	retVal.objectId = objectId;
	retVal.description = description;
	retVal.success = true;

	return retVal;
}


sdl::V1_0::imtbase::CExportObjectPayload CObjectCollectionControllerCompBase::OnExportObject(
			const sdl::V1_0::imtbase::CExportObjectGqlRequest& exportObjectRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CExportObjectPayload response;

	if (!m_objectCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'ObjectCollection' was not set", "CObjectCollectionControllerCompBase");
		return sdl::V1_0::imtbase::CExportObjectPayload();
	}

	sdl::V1_0::imtbase::ExportObjectRequestArguments arguments = exportObjectRequest.GetRequestedArguments();
	QByteArray objectId;
	if (arguments.input->objectId){
		objectId = *arguments.input->objectId;
	}

	QString mimeType;
	if (arguments.input->mimeType){
		mimeType = *arguments.input->mimeType;
	}

	if (!CheckObjectAccess(gqlRequest, {objectId}, imtauth::IDocumentShareInfo::DAL_VIEW, errorMessage)){
		return sdl::V1_0::imtbase::CExportObjectPayload();
	}

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!m_objectCollectionCompPtr->GetObjectData(objectId, dataPtr)){
		errorMessage = QStringLiteral("Unable to export the object with ID: '%1'. Error: Object does not exists").arg(objectId);
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");
		return sdl::V1_0::imtbase::CExportObjectPayload();
	}

	int index = GetMimeTypeIndex(mimeType);
	if (index < 0){
		errorMessage = "Mime type is invalid";
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");
		return sdl::V1_0::imtbase::CExportObjectPayload();
	}

	if (index >= m_importExportObjectFactCompPtr.GetCount()){
		errorMessage = "Import/Export object factory index out of range";
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");
		return sdl::V1_0::imtbase::CExportObjectPayload();
	}

	if (index >= m_filePersistenceCompPtr.GetCount()){
		errorMessage = "File persistence index out of range";
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");
		return sdl::V1_0::imtbase::CExportObjectPayload();
	}

	imtbase::CMimeType mime;
	if (!mime.FromString(mimeType)){
		errorMessage = QStringLiteral("Unable to parse mime type");
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");
		return sdl::V1_0::imtbase::CExportObjectPayload();
	}

	QString extension = GetExtensionFromMimeType(mime);
	QString objectName = GetExportFileName(objectId);

	QTemporaryDir tempDir;
	QString fileName = objectName + "." + extension;
	QString filePathTmp = tempDir.path() + "/" + fileName;

	istd::IChangeableUniquePtr objectPersistenceInstancePtr = m_importExportObjectFactCompPtr.CreateInstance(index);
	if (!objectPersistenceInstancePtr.IsValid()){
		errorMessage = QStringLiteral("Unable to import object to the collection. Error: Object persistence instance is invalid");
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");
		return sdl::V1_0::imtbase::CExportObjectPayload();
	}

	if (!ConvertObject(*dataPtr.GetPtr(), *objectPersistenceInstancePtr.GetPtr(), errorMessage)){
		if (errorMessage.isEmpty()){
			errorMessage = QStringLiteral("Unable to export the object with ID: '%1'. Error: Object conversion failed").arg(objectId);
		}
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");

		return sdl::V1_0::imtbase::CExportObjectPayload();
	}

	if (m_filePersistenceCompPtr[index]->SaveToFile(*objectPersistenceInstancePtr.GetPtr(), filePathTmp) != ifile::IFilePersistence::OS_OK){
		errorMessage = QStringLiteral("Unable to export the object with ID: '%1'. Error: Saving data to the file '%1' failed").arg(objectId, filePathTmp);
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");
		return sdl::V1_0::imtbase::CExportObjectPayload();
	}

	QFile file(filePathTmp);
	if (!file.open(QIODevice::ReadOnly)){
		errorMessage = QStringLiteral("Unable to export the object with ID: '%1'. Error: Unable to open file with name '%1'").arg(objectId, filePathTmp);
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");
		QFile::remove(filePathTmp);
		return sdl::V1_0::imtbase::CExportObjectPayload();
	}

	QByteArray data = file.readAll();
	file.close();

	response.objectId = objectId;
	response.fileData = data.toBase64();
	response.fileName = fileName;
	response.success = true;

	QFile::remove(filePathTmp);

	return response;
}


sdl::V1_0::imtbase::CImportObjectPayload CObjectCollectionControllerCompBase::OnImportObject(
			const sdl::V1_0::imtbase::CImportObjectGqlRequest& importObjectRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CImportObjectPayload response;
	response.success = false;

	const auto arguments = importObjectRequest.GetRequestedArguments();
	if (!arguments.input){
		errorMessage = QStringLiteral("Import parameters are missing");
		return response;
	}
	const auto& input = *arguments.input;
	if (input.preview.value_or(false) || !input.expectedPreview.value_or(QString()).isEmpty()){
		errorMessage = QStringLiteral("This collection does not support import previews");
		return response;
	}

	PreparedObjectImport prepared;
	const QByteArray data = QByteArray::fromBase64(input.fileData.value_or(QByteArray()));
	if (!PrepareObjectImport(input, data, gqlRequest, ImportIdCheck::RequireUnused, prepared, errorMessage) ||
				!InsertPreparedObjectImport(prepared, gqlRequest, errorMessage)){
		return sdl::V1_0::imtbase::CImportObjectPayload();
	}

	response.objectId = prepared.objectId;
	response.success = true;
	return response;
}


bool CObjectCollectionControllerCompBase::PrepareObjectImport(
			const sdl::V1_0::imtbase::CImportObjectInput& input,
			const QByteArray& data,
			const imtgql::CGqlRequest& gqlRequest,
			ImportIdCheck idCheck,
			PreparedObjectImport& prepared,
			QString& errorMessage) const
{
	if (!m_objectCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'ObjectCollection' was not set", "CObjectCollectionControllerCompBase");
		return false;
	}

	const QByteArray typeId = input.typeId.value_or(QByteArray());
	const QString mimeType = input.mimeType.value_or(QString());

	const int index = GetMimeTypeIndex(mimeType);
	if (index < 0){
		errorMessage = "Mime type is invalid";
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");
		return false;
	}
	if (index >= m_importExportObjectFactCompPtr.GetCount()){
		errorMessage = "Import/Export object factory index out of range";
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");
		return false;
	}
	if (index >= m_filePersistenceCompPtr.GetCount()){
		errorMessage = "File persistence index out of range";
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");
		return false;
	}

	istd::IChangeableUniquePtr objectPersistenceInstancePtr = m_importExportObjectFactCompPtr.CreateInstance(index);
	if (!objectPersistenceInstancePtr.IsValid()){
		errorMessage = QStringLiteral("Unable to import object to the collection. Error: Object instance is invalid");
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");

		return false;
	}

	imtbase::CMimeType mime;
	if (!mime.FromString(mimeType)){
		errorMessage = QStringLiteral("Unable to parse mime type");
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");

		return false;
	}

	QString extension = GetExtensionFromMimeType(mime);

	QTemporaryDir tempDir;
	if (!tempDir.isValid()){
		errorMessage = QStringLiteral("A temporary file for the import could not be created");
		return false;
	}
	QString filePathTmp = tempDir.path() + "/" + QUuid::createUuid().toString(QUuid::WithoutBraces) + "." + extension;

	QFile file(filePathTmp);
	if (!file.open(QIODevice::WriteOnly)){
		SendErrorMessage(0, QStringLiteral("Unable to open file with name '%1'").arg(filePathTmp), "CObjectCollectionControllerCompBase");
		return false;
	}

	if (file.write(data) != data.size()){
		errorMessage = QStringLiteral("The temporary import file could not be written");
		return false;
	}
	file.close();

	if (m_filePersistenceCompPtr[index]->LoadFromFile(*objectPersistenceInstancePtr.GetPtr(), filePathTmp) != ifile::IFilePersistence::OS_OK){
		errorMessage = QStringLiteral("The file cannot be read. It is damaged or was not exported from this catalog. Please choose another file.");
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");

		return false;
	}

	// The object of a file can have no ID of its own
	QByteArray objectUuid = imtbase::GetObjectUuid(objectPersistenceInstancePtr.GetPtr());
	if (objectUuid.isEmpty()){
		objectUuid = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
		imtbase::SetObjectUuid(objectPersistenceInstancePtr.GetPtr(), objectUuid);
	}

	imtbase::IObjectCollection::DataPtr existingDataPtr;
	if (idCheck == ImportIdCheck::RequireUnused && m_objectCollectionCompPtr->GetObjectData(objectUuid, existingDataPtr)){
		errorMessage = QStringLiteral("Unable to import object with ID: '%1' to the collection. Error: The object already exists inside the collection").arg(objectUuid);
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");

		return false;
	}

	const int typeIdIndex = GetObjectTypeIdIndex(typeId);
	if (typeIdIndex < 0){
		errorMessage = QStringLiteral("This object type cannot be imported to the collection");
		return false;
	}

	istd::IChangeableUniquePtr collectionObjectInstancePtr = m_objectFactCompPtr.CreateInstance(typeIdIndex);
	if (!collectionObjectInstancePtr.IsValid()){
		errorMessage = QStringLiteral("Unable to import object to the collection. Error: Object instance is invalid");
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");
		return false;
	}

	if (!ConvertObject(*objectPersistenceInstancePtr.GetPtr(), *collectionObjectInstancePtr.GetPtr(), errorMessage)){
		if (errorMessage.isEmpty()){
			errorMessage = QStringLiteral("Unable to import object to the collection. Error: Object conversion failed");
		}
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");

		return false;
	}

	if (!PrepareImportedObject(gqlRequest, *collectionObjectInstancePtr.GetPtr(), errorMessage)){
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");
		return false;
	}

	if (!CheckObjectData(gqlRequest, QByteArray(), *collectionObjectInstancePtr.GetPtr(), errorMessage)){
		return false;
	}

	prepared.objectId = objectUuid;
	prepared.typeId = typeId;
	prepared.name = input.name.value_or(QString());
	prepared.description = input.description.value_or(QString());
	prepared.objectPtr = std::move(collectionObjectInstancePtr);
	return true;
}


bool CObjectCollectionControllerCompBase::InsertPreparedObjectImport(
			const PreparedObjectImport& prepared,
			const imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	istd::TDelPtr<imtbase::IOperationContext> operationContextPtr(
				CreateInsertOperationContext(gqlRequest, prepared.objectId, prepared.objectPtr.GetPtr()));
	const QByteArray insertedId = m_objectCollectionCompPtr->InsertNewObject(
				prepared.typeId, prepared.name, prepared.description, prepared.objectPtr.GetPtr(),
				prepared.objectId, nullptr, nullptr, operationContextPtr.GetPtr());
	if (insertedId.isEmpty()){
		errorMessage = QStringLiteral("Unable to import object with ID: '%1' to the collection. Error: The object could not be inserted into the collection").arg(prepared.objectId);
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");
		return false;
	}

	return true;
}


sdl::V1_0::imtbase::CGetObjectTypeIdPayload CObjectCollectionControllerCompBase::OnGetObjectTypeId(
			const sdl::V1_0::imtbase::CGetObjectTypeIdGqlRequest& getObjectTypeIdRequest,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& /*errorMessage*/) const
{
	if (!m_objectCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'ObjectCollection' was not set", "CObjectCollectionControllerCompBase");
		return sdl::V1_0::imtbase::CGetObjectTypeIdPayload();
	}

	sdl::V1_0::imtbase::GetObjectTypeIdRequestArguments arguments = getObjectTypeIdRequest.GetRequestedArguments();
	QByteArray objectId;
	if (arguments.input->objectId){
		objectId = *arguments.input->objectId;
	}

	sdl::V1_0::imtbase::CGetObjectTypeIdPayload response;

	QByteArray typeId = m_objectCollectionCompPtr->GetObjectTypeId(objectId);
	response.typeId = typeId;

	return response;
}


sdl::V1_0::imtbase::CGetCollectionHeadersPayload CObjectCollectionControllerCompBase::OnGetCollectionHeaders(
			const sdl::V1_0::imtbase::CGetCollectionHeadersGqlRequest& /*getCollectionHeadersRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CGetCollectionHeadersPayload response;

	if (!m_headersProviderCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'HeadersProvider' was not set", "CObjectCollectionControllerCompBase");
		return sdl::V1_0::imtbase::CGetCollectionHeadersPayload();
	}

	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr == nullptr){
		errorMessage = QStringLiteral("Unable to get collection headers. Error: GraphQL context is invalid");
		return sdl::V1_0::imtbase::CGetCollectionHeadersPayload();
	}

	QByteArrayList userPermissions;
	const imtauth::IUserInfo* userInfoPtr = gqlContextPtr->GetUserInfo();
	if (userInfoPtr != nullptr){
		userPermissions = userInfoPtr->GetPermissions();
	}

	QByteArray languageId = gqlContextPtr->GetLanguageId();

	QList<sdl::V1_0::imtbase::CHeaderInfo> headersRepresentationList;
	imtcol::ICollectionHeadersProvider::HeaderIds headerIds = m_headersProviderCompPtr->GetHeaderIds();
	for (const QByteArray& headerId : headerIds){
		imtcol::ICollectionHeadersProvider::HeaderInfo headerInfo;
		if (m_headersProviderCompPtr->GetHeaderInfo(headerId, headerInfo)){
			// Check header permissions
			if (userInfoPtr != nullptr && !userInfoPtr->IsAdmin()){
				QByteArray headerPermission = headerInfo.permissionId;
				if (!headerPermission.isEmpty() && !userPermissions.contains(headerPermission)){
					continue;
				}
			}

			sdl::V1_0::imtbase::CHeaderInfo headerRepresentation;
			headerRepresentation.id = headerInfo.headerId;
			headerRepresentation.filterable = headerInfo.filterable;
			headerRepresentation.sortable = headerInfo.sortable;
			if (headerInfo.valueType == imtcol::ICollectionHeadersProvider::VT_DATE_TIME){
				headerRepresentation.valueType = QStringLiteral("DateTime");
			}

			QString headerName = headerInfo.headerName;
			if (m_translationManagerCompPtr.IsValid()){
				headerName = iqt::GetTranslation(m_translationManagerCompPtr.GetPtr(), headerName.toUtf8(), languageId, QByteArrayLiteral("Attribute"));
			}
			headerRepresentation.name = headerName;

			headersRepresentationList << headerRepresentation;
		}
	}

	response.headers.Emplace();
	response.headers->FromList(headersRepresentationList);

	return response;
}


sdl::V1_0::imtbase::CGetElementsCountPayload CObjectCollectionControllerCompBase::OnGetElementsCount(
			const sdl::V1_0::imtbase::CGetElementsCountGqlRequest& getElementsCountRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CGetElementsCountPayload response;

	if (!m_objectCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'ObjectCollection' was not set", "CObjectCollectionControllerCompBase");
		return sdl::V1_0::imtbase::CGetElementsCountPayload();
	}

	sdl::V1_0::imtbase::GetElementsCountRequestArguments arguments = getElementsCountRequest.GetRequestedArguments();
	iprm::CParamsSet filterParams;
	if (arguments.input->selectionParams){
		sdl::V1_0::imtbase::CParamsSet paramsSet = *arguments.input->selectionParams;
		if (!GetParamsSetFromRepresentation(paramsSet, filterParams)){
			errorMessage = QStringLiteral("Unable to get elements count for collection '%1'. Error: Selection Params parsing failed").arg(*m_collectionIdAttrPtr);
			return sdl::V1_0::imtbase::CGetElementsCountPayload();
		}
	}

	AddAccessFilters(gqlRequest, imtgql::CGqlParamObject(), filterParams);
	ApplyHeaderFilters(gqlRequest, filterParams);

	response.count = m_objectCollectionCompPtr->GetElementsCount(&filterParams);

	return response;
}


sdl::V1_0::imtbase::CGetElementIdsPayload CObjectCollectionControllerCompBase::OnGetElementIds(
			const sdl::V1_0::imtbase::CGetElementIdsGqlRequest& getElementIdsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CGetElementIdsPayload response;

	if (!m_objectCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'ObjectCollection' was not set", "CObjectCollectionControllerCompBase");
		return sdl::V1_0::imtbase::CGetElementIdsPayload();
	}

	sdl::V1_0::imtbase::GetElementIdsRequestArguments arguments = getElementIdsRequest.GetRequestedArguments();
	int offset = 0;
	if (arguments.input->offset){
		offset = *arguments.input->offset;
	}

	int count = -1;
	if (arguments.input->count){
		count = *arguments.input->count;
	}

	iprm::CParamsSet filterParams;
	if (arguments.input->selectionParams){
		sdl::V1_0::imtbase::CParamsSet paramsSet = *arguments.input->selectionParams;
		if (!GetParamsSetFromRepresentation(paramsSet, filterParams)){
			errorMessage = QStringLiteral("Unable to get element IDs for collection '%1'. Error: Selection Params parsing failed").arg(*m_collectionIdAttrPtr);
			return sdl::V1_0::imtbase::CGetElementIdsPayload();
		}
	}

	AddAccessFilters(gqlRequest, imtgql::CGqlParamObject(), filterParams);
	ApplyHeaderFilters(gqlRequest, filterParams);

	imtbase::IObjectCollection::Ids ids = m_objectCollectionCompPtr->GetElementIds(offset, count, &filterParams);
	response.elementIds.Emplace();
	response.elementIds->FromList(ids);

	return response;
}


sdl::V1_0::imtbase::CInsertNewObjectPayload CObjectCollectionControllerCompBase::OnInsertNewObject(
			const sdl::V1_0::imtbase::CInsertNewObjectGqlRequest& insertNewObjectRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CInsertNewObjectPayload response;

	if (!m_objectCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'ObjectCollection' was not set", "CObjectCollectionControllerCompBase");
		return sdl::V1_0::imtbase::CInsertNewObjectPayload();
	}

	sdl::V1_0::imtbase::InsertNewObjectRequestArguments arguments = insertNewObjectRequest.GetRequestedArguments();
	QByteArray objectId;
	if (arguments.input->proposedObjectId){
		objectId = *arguments.input->proposedObjectId;
	}

	QByteArray typeId;
	if (arguments.input->typeId){
		typeId = *arguments.input->typeId;
	}

	QString name;
	if (arguments.input->name){
		name = *arguments.input->name;
	}

	QString description;
	if (arguments.input->description){
		description = *arguments.input->description;
	}

	QByteArray objectData;
	if (arguments.input->objectData){
		objectData = (*arguments.input->objectData).toUtf8();
	}

	istd::IChangeableUniquePtr objectPtr = nullptr;
	if (!objectData.isEmpty()){
		objectPtr = CreateObject(typeId);
		if (!objectPtr.IsValid()){
			errorMessage = QStringLiteral("Unable to insert new object to collection '%1'. Error: Object of type '%2' could not be created").arg(QString::fromUtf8(*m_collectionIdAttrPtr), QString::fromUtf8(typeId));
			return sdl::V1_0::imtbase::CInsertNewObjectPayload();
		}

		if (!DeSerializeObject(*objectPtr.GetPtr(), objectData)){
			errorMessage = QStringLiteral("Unable to insert new object to collection '%1'. Error: Object serialization failed").arg(*m_collectionIdAttrPtr);
			return sdl::V1_0::imtbase::CInsertNewObjectPayload();
		}

		if (!CheckObjectData(gqlRequest, QByteArray(), *objectPtr.GetPtr(), errorMessage)){
			return sdl::V1_0::imtbase::CInsertNewObjectPayload();
		}
	}

	istd::TDelPtr<imtbase::IOperationContext> operationContextPtr(CreateInsertOperationContext(gqlRequest, objectId, objectPtr.GetPtr()));

	QByteArray result = m_objectCollectionCompPtr->InsertNewObject(typeId, name, description, objectPtr.GetPtr(), objectId, nullptr, nullptr, operationContextPtr.GetPtr());
	if (result.isEmpty()){
		errorMessage = imtbase::GetWriteFailureMessage(*m_objectCollectionCompPtr, QStringLiteral("Unable to insert new object to collection '%1'").arg(*m_collectionIdAttrPtr));
		return sdl::V1_0::imtbase::CInsertNewObjectPayload();
	}

	CreateUserActionLog(result, typeId, imtauth::IUserRecentAction::s_createActionTypeId, gqlRequest);
	response.objectId = result;

	return response;
}


sdl::V1_0::imtbase::CSetObjectDataPayload CObjectCollectionControllerCompBase::OnSetObjectData(
			const sdl::V1_0::imtbase::CSetObjectDataGqlRequest& setObjectDataRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CSetObjectDataPayload response;

	if (!m_objectCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'ObjectCollection' was not set", "CObjectCollectionControllerCompBase");
		return sdl::V1_0::imtbase::CSetObjectDataPayload();
	}

	sdl::V1_0::imtbase::SetObjectDataRequestArguments arguments = setObjectDataRequest.GetRequestedArguments();
	QByteArray objectId;
	if (arguments.input->objectId){
		objectId = *arguments.input->objectId;
	}

	QByteArray objectData;
	if (arguments.input->objectData){
		objectData = (*arguments.input->objectData).toUtf8();
	}

	if (!CheckObjectAccess(gqlRequest, {objectId}, imtauth::IDocumentShareInfo::DAL_EDIT, errorMessage)){
		return sdl::V1_0::imtbase::CSetObjectDataPayload();
	}

	QByteArray typeId = m_objectCollectionCompPtr->GetObjectTypeId(objectId);

	if (objectData.isEmpty()){
		errorMessage = QStringLiteral("Unable to set object data to collection '%1'. Error: Object data not provided").arg(*m_collectionIdAttrPtr);
		return sdl::V1_0::imtbase::CSetObjectDataPayload();
	}

	istd::IChangeableUniquePtr objectPtr = CreateObject(typeId);
	if (!objectPtr.IsValid()){
		errorMessage = QStringLiteral("Unable to set object data to collection '%1'. Error: Object of type '%2' could not be created").arg(QString::fromUtf8(*m_collectionIdAttrPtr), QString::fromUtf8(typeId));
		return sdl::V1_0::imtbase::CSetObjectDataPayload();
	}

	if (!DeSerializeObject(*objectPtr.GetPtr(), objectData)){
		errorMessage = QStringLiteral("Unable to set object data to collection '%1'. Error: Object serialization failed").arg(*m_collectionIdAttrPtr);
		return sdl::V1_0::imtbase::CSetObjectDataPayload();
	}

	if (!CheckObjectData(gqlRequest, objectId, *objectPtr.GetPtr(), errorMessage)){
		return sdl::V1_0::imtbase::CSetObjectDataPayload();
	}

	if (!AdaptObjectToStore(gqlRequest, objectId, *objectPtr.GetPtr(), errorMessage)){
		return sdl::V1_0::imtbase::CSetObjectDataPayload();
	}

	istd::TDelPtr<imtbase::IOperationContext> operationContextPtr = nullptr;
	if (m_operationContextControllerCompPtr.IsValid()){
		operationContextPtr = m_operationContextControllerCompPtr->CreateOperationContext("Update", objectId, objectPtr.GetPtr());
	}

	bool ok = m_objectCollectionCompPtr->SetObjectData(objectId, *objectPtr.GetPtr(), istd::IChangeable::CM_WITHOUT_REFS, operationContextPtr.GetPtr());
	if (ok){
		CreateUserActionLog(objectId, typeId, imtauth::IUserRecentAction::s_updateActionTypeId, gqlRequest);
	}
	else{
		// Empty unless the object was changed concurrently: the client keeps its own failure message otherwise
		errorMessage = imtbase::GetWriteFailureMessage(*m_objectCollectionCompPtr, QString());
	}

	response.success = ok;

	return response;
}


sdl::V1_0::imtbase::CGetObjectDataPayload CObjectCollectionControllerCompBase::OnGetObjectData(
			const sdl::V1_0::imtbase::CGetObjectDataGqlRequest& getObjectDataRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CGetObjectDataPayload response;

	if (!m_objectCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'ObjectCollection' was not set", "CObjectCollectionControllerCompBase");
		return sdl::V1_0::imtbase::CGetObjectDataPayload();
	}

	sdl::V1_0::imtbase::GetObjectDataRequestArguments arguments = getObjectDataRequest.GetRequestedArguments();
	QByteArray objectId;
	if (arguments.input->objectId){
		objectId = *arguments.input->objectId;
	}

	if (!CheckObjectAccess(gqlRequest, {objectId}, imtauth::IDocumentShareInfo::DAL_VIEW, errorMessage)){
		return sdl::V1_0::imtbase::CGetObjectDataPayload();
	}

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!m_objectCollectionCompPtr->GetObjectData(objectId, dataPtr)){
		errorMessage = QStringLiteral("Unable to get object data '%1'. Error: Object does not exists").arg(objectId);
		return sdl::V1_0::imtbase::CGetObjectDataPayload();
	}

	QString adaptationError;
	istd::IChangeableUniquePtr adaptedObjectPtr = CreateAdaptedObjectData(objectId, *dataPtr.GetPtr(), gqlRequest, adaptationError);
	if (!adaptationError.isEmpty()){
		errorMessage = adaptationError;
		return sdl::V1_0::imtbase::CGetObjectDataPayload();
	}

	istd::IChangeable* objectToSerializePtr = adaptedObjectPtr.IsValid() ? adaptedObjectPtr.GetPtr() : dataPtr.GetPtr();

	QByteArray objectData;
	if (!SerializeObject(*objectToSerializePtr, objectData)){
		errorMessage = QStringLiteral("Unable to get object data '%1'. Error: Object serializaion failed").arg(objectId);
		return sdl::V1_0::imtbase::CGetObjectDataPayload();
	}

	response.objectData = objectData;

	return response;
}


sdl::V1_0::imtbase::CGetDataMetaInfoPayload CObjectCollectionControllerCompBase::OnGetDataMetaInfo(
			const sdl::V1_0::imtbase::CGetDataMetaInfoGqlRequest& getDataMetaInfoRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CGetDataMetaInfoPayload response;

	if (!m_objectCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'ObjectCollection' was not set", "CObjectCollectionControllerCompBase");
		return sdl::V1_0::imtbase::CGetDataMetaInfoPayload();
	}

	sdl::V1_0::imtbase::GetDataMetaInfoRequestArguments arguments = getDataMetaInfoRequest.GetRequestedArguments();
	QByteArray objectId;
	if (arguments.input->objectId){
		objectId = *arguments.input->objectId;
	}

	if (!CheckObjectAccess(gqlRequest, {objectId}, imtauth::IDocumentShareInfo::DAL_VIEW, errorMessage)){
		return sdl::V1_0::imtbase::CGetDataMetaInfoPayload();
	}

	QByteArray metaInfoData;
	idoc::MetaInfoPtr metaInfo = m_objectCollectionCompPtr->GetDataMetaInfo(objectId);
	if (!SerializeObject(*metaInfo.GetPtr(), metaInfoData)){
		errorMessage = QStringLiteral("Unable to get data meta info for object '%1'. Error: Meta Info serializaion failed").arg(objectId);
		return sdl::V1_0::imtbase::CGetDataMetaInfoPayload();
	}

	response.metaInfoData = metaInfoData;

	return response;
}


sdl::V1_0::imtbase::CGetElementInfoPayload CObjectCollectionControllerCompBase::OnGetElementInfo(
			const sdl::V1_0::imtbase::CGetElementInfoGqlRequest& getElementInfoRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CGetElementInfoPayload response;

	if (!m_objectCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'ObjectCollection' was not set", "CObjectCollectionControllerCompBase");
		return sdl::V1_0::imtbase::CGetElementInfoPayload();
	}

	sdl::V1_0::imtbase::GetElementInfoRequestArguments arguments = getElementInfoRequest.GetRequestedArguments();
	QByteArray objectId;
	if (arguments.input->elementId){
		objectId = *arguments.input->elementId;
	}

	if (!CheckObjectAccess(gqlRequest, {objectId}, imtauth::IDocumentShareInfo::DAL_VIEW, errorMessage)){
		return sdl::V1_0::imtbase::CGetElementInfoPayload();
	}

	sdl::V1_0::imtbase::CParameter parameterInfo;
	parameterInfo.id = objectId;

	QByteArray typeId = m_objectCollectionCompPtr->GetObjectTypeId(objectId);
	parameterInfo.typeId = typeId;

	QString name = m_objectCollectionCompPtr->GetElementInfo(objectId, imtbase::ICollectionInfo::EIT_NAME).toByteArray();
	parameterInfo.name = name;

	QString description = m_objectCollectionCompPtr->GetElementInfo(objectId, imtbase::ICollectionInfo::EIT_DESCRIPTION).toByteArray();
	parameterInfo.description = description;

	bool enabled = m_objectCollectionCompPtr->GetElementInfo(objectId, imtbase::ICollectionInfo::EIT_ENABLED).toBool();
	parameterInfo.enabled = enabled;

	response.elementInfo = parameterInfo;

	return response;
}


sdl::V1_0::imtbase::CGetElementMetaInfoPayload CObjectCollectionControllerCompBase::OnGetElementMetaInfo(
			const sdl::V1_0::imtbase::CGetElementMetaInfoGqlRequest& getElementMetaInfoRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CGetElementMetaInfoPayload response;

	if (!m_objectCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'ObjectCollection' was not set", "CObjectCollectionControllerCompBase");
		return sdl::V1_0::imtbase::CGetElementMetaInfoPayload();
	}

	sdl::V1_0::imtbase::GetElementMetaInfoRequestArguments arguments = getElementMetaInfoRequest.GetRequestedArguments();
	QByteArray objectId;
	if (arguments.input->elementId){
		objectId = *arguments.input->elementId;
	}

	if (!CheckObjectAccess(gqlRequest, {objectId}, imtauth::IDocumentShareInfo::DAL_VIEW, errorMessage)){
		return sdl::V1_0::imtbase::CGetElementMetaInfoPayload();
	}

	idoc::MetaInfoPtr metaInfo = m_objectCollectionCompPtr->GetElementMetaInfo(objectId);
	if (!metaInfo.IsValid()){
		errorMessage = QStringLiteral("Unable to get element meta info for object '%1'. Error: Meta Info is invalid").arg(objectId);
		return sdl::V1_0::imtbase::CGetElementMetaInfoPayload();
	}

	QList<sdl::V1_0::imtbase::CParameter> parameterInfos;
	idoc::IDocumentMetaInfo::MetaInfoTypes metaInfoTypes = metaInfo->GetMetaInfoTypes();
	for (const int& infoType : metaInfoTypes){
		sdl::V1_0::imtbase::CParameter parameterInfo;
		parameterInfo.id = metaInfo->GetMetaInfoId(infoType);
		parameterInfo.name = metaInfo->GetMetaInfoName(infoType);
		parameterInfo.description = metaInfo->GetMetaInfoDescription(infoType);

		QVariant metaInfoValue = metaInfo->GetMetaInfo(infoType);
		parameterInfo.typeId = GetTypeIdOfVariant(metaInfoValue);
		parameterInfo.data = ConvertMetaInfoToString(infoType, metaInfoValue);

		parameterInfos << parameterInfo;
	}

	sdl::V1_0::imtbase::CElementMetaInfo elementMetaInfo;
	elementMetaInfo.infoParams.Emplace();
	elementMetaInfo.infoParams->FromList(parameterInfos);
	response.elementMetaInfo = elementMetaInfo;

	return response;
}


sdl::V1_0::imtbase::CCreateSubCollectionPayload CObjectCollectionControllerCompBase::OnCreateSubCollection(
			const sdl::V1_0::imtbase::CCreateSubCollectionGqlRequest& createSubCollectionRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{

	if (!m_objectCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'ObjectCollection' was not set", "CObjectCollectionControllerCompBase");

		return {};
	}

	const sdl::V1_0::imtbase::CreateSubCollectionRequestInfo& requestInfo	 = createSubCollectionRequest.GetRequestInfo();
	const sdl::V1_0::imtbase::CreateSubCollectionRequestArguments& arguments = createSubCollectionRequest.GetRequestedArguments();

	int offset = 0;
	if (arguments.input->offset){
		offset = *arguments.input->offset;
	}

	int count = -1;
	if (arguments.input->count){
		count = *arguments.input->count;
	}

	iprm::CParamsSet filterParams;
	if (arguments.input->selectionParams){
		sdl::V1_0::imtbase::CParamsSet paramsSet = *arguments.input->selectionParams;
		if (!GetParamsSetFromRepresentation(paramsSet, filterParams)){
			errorMessage = QStringLiteral("Unable to create sub collection '%1'. Error: Selection Params parsing failed").arg(*m_collectionIdAttrPtr);

			return {};
		}
	}

	AddAccessFilters(gqlRequest, imtgql::CGqlParamObject(), filterParams);
	ApplyHeaderFilters(gqlRequest, filterParams);

	if (!requestInfo.isItemsRequested){
		return {};
	}

	istd::TUniqueInterfacePtr<imtbase::IObjectCollectionIterator> objectCollectionIterator = m_objectCollectionCompPtr->CreateObjectCollectionIterator(QByteArray(), offset, count, &filterParams);
	if(!objectCollectionIterator.IsValid()){
		errorMessage = QStringLiteral("Unable to create sub-collection '%1'. Error: failed to create an iterator on collection.").arg(*m_collectionIdAttrPtr);

		return {};
	}

	sdl::V1_0::imtbase::CCreateSubCollectionPayload response;
	imtsdl::TElementList<sdl::V1_0::imtbase::CSubCollectionItem>& collectionItems = response.items.emplace();

	while(objectCollectionIterator->Next()){
		const QByteArray objectId = objectCollectionIterator->GetObjectId();

		sdl::V1_0::imtbase::CSubCollectionItem collectionItem;

		if (requestInfo.items.isItemInfoRequested){
			sdl::V1_0::imtbase::CParameter parameterInfo;

			if (requestInfo.items.itemInfo.isIdRequested){
				parameterInfo.id = objectId;
			}

			if (requestInfo.items.itemInfo.isTypeIdRequested){
				QByteArray typeId = objectCollectionIterator->GetObjectTypeId();
				if (typeId.isEmpty()){
					typeId = m_objectCollectionCompPtr->GetObjectTypeId(objectId);
				}
				parameterInfo.typeId = typeId;
			}

			if (requestInfo.items.itemInfo.isNameRequested){
				QVariant nameVal = objectCollectionIterator->GetElementInfo(imtbase::ICollectionInfo::EIT_NAME);
				if (!nameVal.isValid() || nameVal.isNull()){
					nameVal = objectCollectionIterator->GetElementInfo(QByteArrayLiteral("Name"));
				}
				parameterInfo.name = nameVal.toString();
			}

			if (requestInfo.items.itemInfo.isEnabledRequested){
				parameterInfo.enabled = objectCollectionIterator->GetElementInfo(imtbase::ICollectionInfo::EIT_ENABLED).toBool();
			}

			if (requestInfo.items.itemInfo.isDescriptionRequested){
				QVariant descVal = objectCollectionIterator->GetElementInfo(imtbase::ICollectionInfo::EIT_DESCRIPTION);
				if (!descVal.isValid() || descVal.isNull()){
					descVal = objectCollectionIterator->GetElementInfo(QByteArrayLiteral("Description"));
				}
				parameterInfo.description = descVal.toString();
			}

			collectionItem.itemInfo = parameterInfo;
		}

		if (requestInfo.items.isItemDataRequested){
			QByteArray itemDataInfo;

			imtbase::IObjectCollection::DataPtr dataPtr;
			if (!objectCollectionIterator->GetObjectData(dataPtr)){
				SendErrorMessage(0, QStringLiteral("Failed to serialize object with id '%1' while creating sub-collection '%2'").arg(objectId, *m_collectionIdAttrPtr), __func__);
			}
			else if (SerializeObject(*dataPtr.GetPtr(), itemDataInfo)){
				collectionItem.itemData = itemDataInfo;
			}
		}

		if (requestInfo.items.isMetaInfoRequested){
			QByteArray elementMetaInfoData;
			idoc::MetaInfoPtr metaInfo = objectCollectionIterator->GetCollectionMetaInfo();
			if (metaInfo.IsValid() && SerializeObject(*metaInfo.GetPtr(), elementMetaInfoData)){
				collectionItem.metaInfo = elementMetaInfoData;
			}
		}

		if (requestInfo.items.isDataMetaInfoRequested){
			QByteArray dataMetaInfo;
			idoc::MetaInfoPtr dataMetaInfoPtr = objectCollectionIterator->GetDataMetaInfo();
			if (dataMetaInfoPtr.IsValid() && SerializeObject(*dataMetaInfoPtr.GetPtr(), dataMetaInfo)){
				collectionItem.dataMetaInfo = dataMetaInfo;
			}
		}

		collectionItems << collectionItem;
	}

	return response;
}


sdl::V1_0::imtbase::CGetDocumentAccessPayload CObjectCollectionControllerCompBase::OnGetDocumentAccess(
			const sdl::V1_0::imtbase::CGetDocumentAccessGqlRequest& getDocumentAccessRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CGetDocumentAccessPayload response;
	response.items.Emplace();

	sdl::V1_0::imtbase::GetDocumentAccessRequestArguments arguments = getDocumentAccessRequest.GetRequestedArguments();
	QByteArrayList objectIds;
	if (arguments.input->objectIds){
		objectIds = UniqueIds(arguments.input->objectIds->ToList());
	}

	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	const QByteArray tenantId = gqlContextPtr != nullptr ? gqlContextPtr->GetTenantId() : QByteArray();
	const QByteArrayList ownObjectIds = GetOwnObjectIds(gqlRequest, objectIds);
	imtbase::TenantType ownerTenantType = imtbase::TT_ORGANIZATION;
	const QByteArray ownerTenantId = GetShareOwnerId(gqlRequest, ownerTenantType);
	QSet<QByteArray> systemObjectIds;
	if (!GetSystemObjectIds(objectIds, systemObjectIds)){
		errorMessage = QStringLiteral("Unable to get the document access for collection '%1'. Error: The spaces of the documents could not be read").arg(*m_collectionIdAttrPtr);

		return response;
	}

	for (const QByteArray& objectId : objectIds){
		sdl::V1_0::imtbase::CDocumentAccess accessInfo;
		accessInfo.objectId = objectId;
		accessInfo.accessLevel = DocumentAccessLevelToString(imtauth::IDocumentShareInfo::DAL_NONE);
		accessInfo.isSystem = systemObjectIds.contains(objectId);

		QString viewErrorMessage;
		if (CheckObjectAccess(gqlRequest, {objectId}, imtauth::IDocumentShareInfo::DAL_VIEW, viewErrorMessage)){
			const QByteArray sourceRevision = CreateSourceRevision(objectId, GetStoredRevisionState(objectId));
			if (!sourceRevision.isEmpty()){
				accessInfo.sourceRevision = QString::fromUtf8(sourceRevision);
			}
		}

		// A system document is of no space and never shared: the superuser changes it, everyone else reads it
		if (systemObjectIds.contains(objectId)){
			QString accessErrorMessage;
			if (CheckObjectAccess(gqlRequest, {objectId}, imtauth::IDocumentShareInfo::DAL_OWNER, accessErrorMessage)){
				accessInfo.accessLevel = DocumentAccessLevelToString(imtauth::IDocumentShareInfo::DAL_OWNER);
			}
			else if (CheckObjectAccess(gqlRequest, {objectId}, imtauth::IDocumentShareInfo::DAL_VIEW, accessErrorMessage)){
				accessInfo.accessLevel = DocumentAccessLevelToString(imtauth::IDocumentShareInfo::DAL_VIEW);
			}

			accessInfo.ownerTenantId = imtbase::s_systemTenantId.toByteArray();
			accessInfo.ownerTenantName = GetSystemSpaceName(gqlRequest);
			response.items->push_back(accessInfo);

			continue;
		}

		imtauth::DocumentShares shares;
		if (m_documentShareManagerCompPtr.IsValid()){
			shares = m_documentShareManagerCompPtr->GetDocumentShares(objectId);
		}

		if (ownObjectIds.contains(objectId)){
			accessInfo.accessLevel = DocumentAccessLevelToString(imtauth::IDocumentShareInfo::DAL_OWNER);
			accessInfo.ownerTenantId = ownerTenantId;
			accessInfo.sharesCount = imtbase::narrow_cast<int>(shares.size());
		}
		else{
			// The share is the one the filter would select for this user, so its level is checked by the storage
			for (const imtauth::IDocumentShareInfoSharedPtr& sharePtr : shares){
				if (sharePtr->GetTargetTenantId() != tenantId || tenantId.isEmpty()){
					continue;
				}

				imtauth::IDocumentShareInfo::AccessLevel accessLevel = imtauth::IDocumentShareInfo::DAL_NONE;
				if (CheckObjectAccessInScope(gqlRequest, {objectId}, imtauth::SS_INCOMING, imtauth::IDocumentShareInfo::DAL_EDIT)){
					accessLevel = imtauth::IDocumentShareInfo::DAL_EDIT;
				}
				else if (CheckObjectAccessInScope(gqlRequest, {objectId}, imtauth::SS_INCOMING, imtauth::IDocumentShareInfo::DAL_VIEW)){
					accessLevel = imtauth::IDocumentShareInfo::DAL_VIEW;
				}

				if (accessLevel != imtauth::IDocumentShareInfo::DAL_NONE){
					accessInfo.accessLevel = DocumentAccessLevelToString(accessLevel);
					accessInfo.ownerTenantId = sharePtr->GetOwnerTenantId();
					accessInfo.ownerTenantName = sharePtr->GetOwnerTenantName();
					accessInfo.shareId = sharePtr->GetShareId();
				}

				break;
			}

			QString accessErrorMessage;
			if (!accessInfo.shareId.has_value() && CheckObjectAccess(gqlRequest, {objectId}, imtauth::IDocumentShareInfo::DAL_OWNER, accessErrorMessage)){
				// The object belongs to no organization
				accessInfo.accessLevel = DocumentAccessLevelToString(imtauth::IDocumentShareInfo::DAL_OWNER);
			}
		}

		response.items->push_back(accessInfo);
	}

	return response;
}


sdl::V1_0::imtbase::CGetDocumentSharesPayload CObjectCollectionControllerCompBase::OnGetDocumentShares(
			const sdl::V1_0::imtbase::CGetDocumentSharesGqlRequest& getDocumentSharesRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CGetDocumentSharesPayload response;

	if (!m_documentShareManagerCompPtr.IsValid()){
		errorMessage = QStringLiteral("Document sharing is not enabled for the collection '%1'").arg(QString::fromUtf8(*m_collectionIdAttrPtr));
		return response;
	}

	sdl::V1_0::imtbase::GetDocumentSharesRequestArguments arguments = getDocumentSharesRequest.GetRequestedArguments();
	QByteArray objectId;
	if (arguments.input->objectId){
		objectId = *arguments.input->objectId;
	}

	if (GetOwnObjectIds(gqlRequest, {objectId}).isEmpty()){
		errorMessage = QStringLiteral("Only the organization owning the document can see its shares");
		return response;
	}

	// The organization or the user in its personal space; only an organization has shares made before the contracts bound them
	imtbase::TenantType ownerTenantType = imtbase::TT_ORGANIZATION;
	const QByteArray ownerTenantId = GetShareOwnerId(gqlRequest, ownerTenantType);
	if (ownerTenantType == imtbase::TT_ORGANIZATION){
		m_documentShareManagerCompPtr->RemoveUnrelatedShares(ownerTenantId);
	}

	response.shares.Emplace();
	for (const imtauth::IDocumentShareInfoSharedPtr& sharePtr : m_documentShareManagerCompPtr->GetDocumentShares(objectId)){
		response.shares->push_back(CreateDocumentShareRepresentation(*sharePtr, m_documentShareManagerCompPtr.GetPtr(), ownerTenantId, ownerTenantType));
	}

	return response;
}


sdl::V1_0::imtbase::CGetDocumentShareTargetsPayload CObjectCollectionControllerCompBase::OnGetDocumentShareTargets(
			const sdl::V1_0::imtbase::CGetDocumentShareTargetsGqlRequest& getDocumentShareTargetsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CGetDocumentShareTargetsPayload response;

	if (!m_documentShareManagerCompPtr.IsValid()){
		errorMessage = QStringLiteral("Document sharing is not enabled for the collection '%1'").arg(QString::fromUtf8(*m_collectionIdAttrPtr));
		return response;
	}

	// An organization, or a user giving documents of its personal space under contracts with people
	imtbase::TenantType ownerTenantType = imtbase::TT_ORGANIZATION;
	const QByteArray tenantId = GetShareOwnerId(gqlRequest, ownerTenantType);
	if (tenantId.isEmpty()){
		response.errorMessage = QStringLiteral("Documents can only be shared within an organization or from the personal space");
		return response;
	}

	sdl::V1_0::imtbase::GetDocumentShareTargetsRequestArguments arguments = getDocumentShareTargetsRequest.GetRequestedArguments();
	QByteArrayList objectIds;
	if (arguments.input->objectIds){
		objectIds = UniqueIds(arguments.input->objectIds->ToList());
	}

	if (objectIds.isEmpty() || GetOwnObjectIds(gqlRequest, objectIds).size() != objectIds.size()){
		response.errorMessage = QStringLiteral("Only documents of the own organization can be shared");
		return response;
	}

	bool isRead = false;
	const imtauth::RelatedTenantInfos targets = m_documentShareManagerCompPtr->GetShareTargets(tenantId, &isRead, ownerTenantType);
	if (!isRead){
		response.errorMessage = ownerTenantType == imtbase::TT_USER
					? QStringLiteral("The contracts of the user could not be read. Try again.")
					: QStringLiteral("The contracts of the organization could not be read. Try again.");
		return response;
	}

	if (ownerTenantType == imtbase::TT_ORGANIZATION){
		m_documentShareManagerCompPtr->RemoveUnrelatedShares(tenantId);
	}

	// The shares of the documents by the organization and the contract they are made under
	QHash<QByteArray, QList<imtauth::IDocumentShareInfoSharedPtr>> sharesByTarget;
	for (const QByteArray& objectId : objectIds){
		for (const imtauth::IDocumentShareInfoSharedPtr& sharePtr : m_documentShareManagerCompPtr->GetDocumentShares(objectId)){
			if (sharePtr.IsValid()){
				sharesByTarget[sharePtr->GetTargetTenantId() + '/' + sharePtr->GetContractId()].append(sharePtr);
			}
		}
	}

	// The contracts in the order the organizations name them, each with the organizations it allows to share with
	QByteArrayList contractIds;
	QHash<QByteArray, sdl::V1_0::imtbase::CDocumentShareContract> contracts;
	for (const imtauth::RelatedTenantInfo& target : targets){
		for (const imtauth::ContractTitle& title : target.sharingContracts){
			if (!contracts.contains(title.contractId)){
				sdl::V1_0::imtbase::CDocumentShareContract contractData;
				contractData.contractId = title.contractId;
				contractData.number = title.number;
				contractData.name = title.name;
				contractData.targets.Emplace();
				contracts.insert(title.contractId, contractData);
				contractIds.append(title.contractId);
			}

			const QList<imtauth::IDocumentShareInfoSharedPtr> shares = sharesByTarget.value(target.tenantId + '/' + title.contractId);
			sdl::V1_0::imtbase::CDocumentShareTarget targetData;
			targetData.tenantId = target.tenantId;
			targetData.tenantName = target.tenantName;
			targetData.sharedCount = imtbase::narrow_cast<int>(shares.size());
			if (objectIds.size() == 1 && !shares.isEmpty()){
				targetData.shareId = shares.first()->GetShareId();
				targetData.accessLevel = DocumentAccessLevelToString(shares.first()->GetAccessLevel());
			}

			contracts[title.contractId].targets->push_back(targetData);
		}
	}

	response.contracts.Emplace();
	for (const QByteArray& contractId : contractIds){
		response.contracts->push_back(contracts.value(contractId));
	}

	return response;
}


sdl::V1_0::imtbase::CShareDocumentsPayload CObjectCollectionControllerCompBase::OnShareDocuments(
			const sdl::V1_0::imtbase::CShareDocumentsGqlRequest& shareDocumentsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CShareDocumentsPayload response;

	if (!m_documentShareManagerCompPtr.IsValid()){
		errorMessage = QStringLiteral("Document sharing is not enabled for the collection '%1'").arg(QString::fromUtf8(*m_collectionIdAttrPtr));
		return response;
	}

	// An organization, or a user giving documents of its personal space under contracts with people
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	imtbase::TenantType ownerTenantType = imtbase::TT_ORGANIZATION;
	const QByteArray tenantId = GetShareOwnerId(gqlRequest, ownerTenantType);
	if (tenantId.isEmpty() || gqlContextPtr == nullptr){
		errorMessage = QStringLiteral("Documents can only be shared within an organization or from the personal space");
		return response;
	}

	sdl::V1_0::imtbase::ShareDocumentsRequestArguments arguments = shareDocumentsRequest.GetRequestedArguments();

	QByteArrayList objectIds;
	QHash<QByteArray, QString> objectNames;
	if (arguments.input->objectIds){
		const QByteArrayList requestedIds = arguments.input->objectIds->ToList();
		const QList<QString> requestedNames = arguments.input->objectNames ? arguments.input->objectNames->ToList() : QList<QString>();
		for (int i = 0; i < requestedIds.size() && i < requestedNames.size(); ++i){
			objectNames.insert(requestedIds[i], requestedNames[i]);
		}

		objectIds = UniqueIds(requestedIds);
	}

	// The organizations with the contract each one gets the documents under; the same organization may come under several contracts
	const QByteArrayList requestedTargetIds = arguments.input->targetTenantIds ? arguments.input->targetTenantIds->ToList() : QByteArrayList();
	const QByteArrayList requestedContractIds = arguments.input->targetContractIds ? arguments.input->targetContractIds->ToList() : QByteArrayList();
	if (!requestedContractIds.isEmpty() && requestedContractIds.size() != requestedTargetIds.size()){
		errorMessage = QStringLiteral("Every target organization needs its contract");
		return response;
	}

	const QByteArray contractId = arguments.input->contractId.value_or(QByteArray());
	QList<QPair<QByteArray, QByteArray>> targets;
	for (int i = 0; i < requestedTargetIds.size(); ++i){
		const QPair<QByteArray, QByteArray> target(requestedTargetIds[i], requestedContractIds.isEmpty() ? contractId : requestedContractIds[i]);
		if (!target.first.isEmpty() && !targets.contains(target)){
			targets.append(target);
		}
	}

	if (objectIds.isEmpty() || targets.isEmpty()){
		errorMessage = QStringLiteral("Documents and target organizations are required");
		return response;
	}

	const imtauth::IDocumentShareInfo::AccessLevel accessLevel = DocumentAccessLevelFromString(arguments.input->accessLevel.value_or(QString()));
	if (accessLevel == imtauth::IDocumentShareInfo::DAL_NONE){
		errorMessage = QStringLiteral("Invalid access level");
		return response;
	}

	const QString validUntilText = arguments.input->validUntil.value_or(QString());
	const QDateTime validUntil = QDateTime::fromString(validUntilText, Qt::ISODateWithMs);
	if (!validUntilText.isEmpty() && (!validUntil.isValid() || validUntil <= QDateTime::currentDateTimeUtc())){
		errorMessage = QStringLiteral("Invalid expiration time '%1'").arg(validUntilText);
		return response;
	}

	if (GetOwnObjectIds(gqlRequest, objectIds).size() != objectIds.size()){
		errorMessage = QStringLiteral("Only documents of the own organization can be shared");
		return response;
	}

	// Many documents go to every organization under its contract, or none: the organizations and the contracts are checked first
	for (const QPair<QByteArray, QByteArray>& target : std::as_const(targets)){
		QString targetErrorMessage;
		if (!m_documentShareManagerCompPtr->CanShare(tenantId, target.first, target.second, &targetErrorMessage, ownerTenantType)){
			response.errorMessage = targetErrorMessage;
			errorMessage = targetErrorMessage;

			return response;
		}
	}

	const imtauth::IUserInfo* userInfoPtr = gqlContextPtr->GetUserInfo();
	const imtauth::CIdentifiableUserInfo* identifiableUserInfoPtr = dynamic_cast<const imtauth::CIdentifiableUserInfo*>(userInfoPtr);

	// The organization receiving the documents of a user sees whose they are
	const QString userOwnerName = ownerTenantType == imtbase::TT_USER && userInfoPtr != nullptr ? userInfoPtr->GetName() : QString();

	imtauth::DocumentShares requestedShares;
	for (const QByteArray& objectId : objectIds){
		QString objectName = m_objectCollectionCompPtr->GetElementInfo(objectId, imtbase::ICollectionInfo::EIT_NAME).toString();
		if (objectName.isEmpty()){
			objectName = objectNames.value(objectId).trimmed();
		}

		for (const QPair<QByteArray, QByteArray>& target : std::as_const(targets)){
			istd::TUniqueInterfacePtr<imtauth::IDocumentShareInfo> shareInfoPtr(new imtauth::CIdentifiableDocumentShareInfo);
			shareInfoPtr->SetCollectionId(*m_collectionIdAttrPtr);
			shareInfoPtr->SetEntityId(objectId);
			shareInfoPtr->SetEntityName(objectName);
			shareInfoPtr->SetOwnerTenantId(tenantId);
			shareInfoPtr->SetOwnerTenantName(userOwnerName);
			shareInfoPtr->SetTargetTenantId(target.first);
			shareInfoPtr->SetContractId(target.second);
			shareInfoPtr->SetAccessLevel(accessLevel);
			shareInfoPtr->SetValidUntil(validUntil);
			shareInfoPtr->SetMessage(arguments.input->message.value_or(QString()));
			if (identifiableUserInfoPtr != nullptr){
				shareInfoPtr->SetCreatedByUserId(identifiableUserInfoPtr->GetObjectUuid());
			}

			requestedShares.append(imtauth::IDocumentShareInfoSharedPtr::CreateFromUnique(std::move(shareInfoPtr)));
		}
	}

	// All the shares or none; the journal tells only what was done
	QString shareErrorMessage;
	const QByteArrayList shareIds = m_documentShareManagerCompPtr->ShareDocuments(requestedShares, &shareErrorMessage, ownerTenantType);
	if (shareIds.isEmpty()){
		response.errorMessage = shareErrorMessage;
		errorMessage = shareErrorMessage;

		return response;
	}

	imtauth::DocumentShares sharedShares;
	for (const QByteArray& shareId : std::as_const(shareIds)){
		imtauth::IDocumentShareInfoUniquePtr sharePtr = m_documentShareManagerCompPtr->GetShare(shareId);
		if (sharePtr.IsValid()){
			sharedShares.append(imtauth::IDocumentShareInfoSharedPtr::CreateFromUnique(std::move(sharePtr)));
		}
	}

	RecordShareEvents(m_contractDocumentJournalCompPtr.GetPtr(), gqlRequest, imtauth::IContractEventInfo::ET_DOCUMENTS_SHARED, sharedShares, false);

	response.shareIds.Emplace();
	response.shareIds->FromList(shareIds);

	return response;
}


sdl::V1_0::imtbase::CRevokeDocumentSharesPayload CObjectCollectionControllerCompBase::OnRevokeDocumentShares(
			const sdl::V1_0::imtbase::CRevokeDocumentSharesGqlRequest& revokeDocumentSharesRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CRevokeDocumentSharesPayload response;
	response.success = false;

	if (!m_documentShareManagerCompPtr.IsValid()){
		errorMessage = QStringLiteral("Document sharing is not enabled for the collection '%1'").arg(QString::fromUtf8(*m_collectionIdAttrPtr));
		return response;
	}

	sdl::V1_0::imtbase::RevokeDocumentSharesRequestArguments arguments = revokeDocumentSharesRequest.GetRequestedArguments();
	QByteArrayList shareIds;
	if (arguments.input->shareIds){
		shareIds = UniqueIds(arguments.input->shareIds->ToList());
	}

	// The organization, or the user giving documents of its personal space
	imtbase::TenantType ownerTenantType = imtbase::TT_ORGANIZATION;
	const QByteArray tenantId = GetShareOwnerId(gqlRequest, ownerTenantType);

	imtauth::DocumentShares revokedShares;
	for (const QByteArray& shareId : shareIds){
		imtauth::IDocumentShareInfoUniquePtr sharePtr = m_documentShareManagerCompPtr->GetShare(shareId);
		if (!sharePtr.IsValid() || tenantId.isEmpty() || sharePtr->GetOwnerTenantId() != tenantId || sharePtr->GetCollectionId() != *m_collectionIdAttrPtr){
			errorMessage = QStringLiteral("Only the organization owning the document can revoke its shares");
			return response;
		}

		revokedShares.append(imtauth::IDocumentShareInfoSharedPtr::CreateFromUnique(std::move(sharePtr)));
	}

	// A nullable payload field tells whether it is set, not its value: the result is kept apart
	const bool isDone = m_documentShareManagerCompPtr->RemoveShares(shareIds);
	response.success = isDone;
	if (isDone){
		RecordShareEvents(m_contractDocumentJournalCompPtr.GetPtr(), gqlRequest, imtauth::IContractEventInfo::ET_DOCUMENT_SHARES_REVOKED, revokedShares, false);
	}

	return response;
}

sdl::V1_0::imtbase::CTransferDocumentsPayload CObjectCollectionControllerCompBase::OnTransferDocuments(
			const sdl::V1_0::imtbase::CTransferDocumentsGqlRequest& transferDocumentsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CTransferDocumentsPayload response;

	if (!m_documentTenantTransferCompPtr.IsValid() || !m_spaceAccessProviderCompPtr.IsValid()){
		errorMessage = TranslateTransferText(gqlRequest, QT_TRANSLATE_NOOP("CObjectCollectionControllerCompBase", "Documents of the collection '%1' cannot be transferred")).arg(QString::fromUtf8(*m_collectionIdAttrPtr));
		return response;
	}

	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr == nullptr || gqlContextPtr->GetPrincipalKind() != imtgql::IGqlContext::PK_USER || gqlContextPtr->GetUserId().isEmpty()){
		errorMessage = TranslateTransferText(gqlRequest, QT_TRANSLATE_NOOP("CObjectCollectionControllerCompBase", "Only a user can transfer documents"));
		return response;
	}

	const QByteArray userId = gqlContextPtr->GetUserId();
	const bool isSuperuser = imtauthgql::IsSuperuserRequest(gqlRequest);
	const bool hasRequestPermissionBoundary = gqlContextPtr->HasPermissionBoundary();

	sdl::V1_0::imtbase::TransferDocumentsRequestArguments arguments = transferDocumentsRequest.GetRequestedArguments();
	QByteArrayList objectIds;
	if (arguments.input->objectIds){
		objectIds = UniqueIds(arguments.input->objectIds->ToList());
	}

	QByteArray targetTenantId = arguments.input->targetTenantId.value_or(QByteArray());
	imtbase::TenantType targetTenantType = imtbase::TT_ORGANIZATION;
	if (objectIds.isEmpty() || targetTenantId.isEmpty() || !imtbase::TenantTypeFromString(arguments.input->targetTenantType.value_or(QString()), targetTenantType)){
		errorMessage = TranslateTransferText(gqlRequest, QT_TRANSLATE_NOOP("CObjectCollectionControllerCompBase", "Documents and the target space are required"));
		return response;
	}

	// There is one space of the system documents, whatever ID the client gives it
	if (targetTenantType == imtbase::TT_SYSTEM){
		targetTenantId = imtbase::s_systemTenantId.toByteArray();
	}

	const bool isDryRun = arguments.input->dryRun.value_or(false);

	// The documents leave the space of the session; the superuser moves the documents of any space
	imtbase::TenantType sourceTenantType = imtbase::TT_ORGANIZATION;
	const QByteArray sourceTenantId = imtgql::GetDataTenantId(*gqlContextPtr, sourceTenantType);
	bool mayBypassPermissions = false;
	if (targetTenantType == imtbase::TT_SYSTEM){
		// The space of the system documents is no space of a user: only the superuser makes documents system ones
		if (!isSuperuser || hasRequestPermissionBoundary){
			errorMessage = TranslateTransferText(gqlRequest, QT_TRANSLATE_NOOP("CObjectCollectionControllerCompBase", "Only the superuser can make system documents"));
			response.errorMessage = errorMessage;
			return response;
		}

		mayBypassPermissions = true;
	}
	else if (!CheckTransferSpaces(gqlRequest, sourceTenantId, sourceTenantType, targetTenantId, targetTenantType, mayBypassPermissions, response, errorMessage)){
		return response;
	}

	imtauth::IDocumentTenantTransfer::DocumentOwners owners;
	if (!m_documentTenantTransferCompPtr->GetDocumentOwners(objectIds, owners)){
		errorMessage = TranslateTransferText(gqlRequest, QT_TRANSLATE_NOOP("CObjectCollectionControllerCompBase", "The owners of the documents could not be read. Try again."));
		return response;
	}

	// The superuser gives a document without a space the target space
	QSet<QByteArray> unboundIds;
	if (mayBypassPermissions){
		QByteArrayList ownerlessIds;
		for (const QByteArray& objectId : std::as_const(objectIds)){
			if (!owners.contains(objectId)){
				ownerlessIds.append(objectId);
			}
		}

		QByteArrayList readUnboundIds;
		if (!m_documentTenantTransferCompPtr->GetUnboundDocuments(ownerlessIds, readUnboundIds)){
			errorMessage = TranslateTransferText(gqlRequest, QT_TRANSLATE_NOOP("CObjectCollectionControllerCompBase", "The owners of the documents could not be read. Try again."));
			return response;
		}

		unboundIds = QSet<QByteArray>(readUnboundIds.cbegin(), readUnboundIds.cend());
	}

	QList<sdl::V1_0::imtbase::CDocumentTransferItem> items;
	QHash<QByteArray, imtauth::DocumentShares> sharesByObject;
	for (const QByteArray& objectId : std::as_const(objectIds)){
		sdl::V1_0::imtbase::CDocumentTransferItem item;
		item.objectId = objectId;
		item.status = QStringLiteral("Skipped");

		const imtauth::IDocumentTenantTransfer::DocumentOwner owner = owners.value(objectId);
		const bool isInSource = owners.contains(objectId) && owner.tenantId == sourceTenantId && owner.tenantType == sourceTenantType;
		// A document of another space is not told apart from a missing one
		if (!mayBypassPermissions && !isInSource){
			item.reason = TranslateTransferText(gqlRequest, QT_TRANSLATE_NOOP("CObjectCollectionControllerCompBase", "The document is not in this space: it was moved or removed"));
			items.append(item);
			continue;
		}

		if (!owners.contains(objectId)){
			if (!unboundIds.contains(objectId)){
				item.reason = TranslateTransferText(gqlRequest, QT_TRANSLATE_NOOP("CObjectCollectionControllerCompBase", "The document belongs to more than one space"));
				items.append(item);
				continue;
			}

			// An ID without a binding may be of no document at all
			if (m_objectCollectionCompPtr->GetObjectTypeId(objectId).isEmpty()){
				item.reason = TranslateTransferText(gqlRequest, QT_TRANSLATE_NOOP("CObjectCollectionControllerCompBase", "The document is not in this space: it was moved or removed"));
				items.append(item);
				continue;
			}
		}

		item.name = m_objectCollectionCompPtr->GetElementInfo(objectId, imtbase::ICollectionInfo::EIT_NAME).toString();

		QString reason;
		if (!mayBypassPermissions && owner.createdByUserId != userId){
			item.reason = TranslateTransferText(gqlRequest, QT_TRANSLATE_NOOP("CObjectCollectionControllerCompBase", "Only the author can transfer the document"));
		}
		else if (owner.tenantId == targetTenantId && owner.tenantType == targetTenantType){
			item.reason = TranslateTransferText(gqlRequest, QT_TRANSLATE_NOOP("CObjectCollectionControllerCompBase", "The document is already in the target space"));
		}
		else if (!CheckDocumentTransfer(gqlRequest, objectId, targetTenantId, targetTenantType, reason)){
			item.reason = reason;
		}
		else{
			// Shares that could not be read could not be revoked either
			bool areSharesRead = true;
			if (m_documentShareManagerCompPtr.IsValid()){
				const imtauth::DocumentShares shares = m_documentShareManagerCompPtr->GetDocumentShares(objectId, &areSharesRead);
				sharesByObject.insert(objectId, SelectSharesByOwner(shares, owner.tenantId));
			}

			if (areSharesRead){
				item.status = QStringLiteral("Ready");
				item.sharesCount = imtbase::narrow_cast<int>(sharesByObject.value(objectId).size());
			}
			else{
				sharesByObject.remove(objectId);
				item.reason = TranslateTransferText(gqlRequest, QT_TRANSLATE_NOOP("CObjectCollectionControllerCompBase", "The shares of the document could not be read. Try again."));
			}
		}

		items.append(item);
	}

	if (!isDryRun){
		TransferReadyDocuments(gqlRequest, owners, sharesByObject, targetTenantId, targetTenantType, items);
	}

	response.items.Emplace();
	for (const sdl::V1_0::imtbase::CDocumentTransferItem& item : std::as_const(items)){
		response.items->push_back(item);
	}

	return response;
}


bool CObjectCollectionControllerCompBase::CheckTransferSpaces(
			const imtgql::CGqlRequest& gqlRequest,
			const QByteArray& sourceTenantId,
			imtbase::TenantType sourceTenantType,
			const QByteArray& targetTenantId,
			imtbase::TenantType targetTenantType,
			bool& mayBypassPermissions,
			sdl::V1_0::imtbase::CTransferDocumentsPayload& response,
			QString& errorMessage) const
{
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	const bool isSuperuser = imtauthgql::IsSuperuserRequest(gqlRequest);
	const bool hasRequestPermissionBoundary = gqlContextPtr != nullptr && gqlContextPtr->HasPermissionBoundary();
	mayBypassPermissions = false;

	imtauthgql::ISpaceAccessProvider::SpaceAccess sourceAccess;
	bool hasSourceAccess = false;
	if (sourceTenantType == imtbase::TT_ORGANIZATION && (!isSuperuser || hasRequestPermissionBoundary)){
		if (!m_spaceAccessProviderCompPtr->GetSpaceAccess(gqlRequest, sourceTenantId, sourceTenantType, sourceAccess)){
			errorMessage = TranslateTransferText(gqlRequest, QT_TRANSLATE_NOOP("CObjectCollectionControllerCompBase", "The access to the organization could not be read. Try again."));
			return false;
		}
		hasSourceAccess = true;
		if (!sourceAccess.hasAccess){
			errorMessage = TranslateTransferText(gqlRequest, QT_TRANSLATE_NOOP("CObjectCollectionControllerCompBase", "The user may not transfer documents of the organization"));
			response.errorMessage = errorMessage;
			return false;
		}
		AddImpliedSpacePermissions(gqlRequest, sourceTenantType, sourceAccess);
		const bool sourceIsBounded = hasRequestPermissionBoundary || sourceAccess.hasPermissionBoundary;
		if ((!isSuperuser || sourceIsBounded) && !HoldsSpacePermissions(gqlRequest, sourceAccess, {imtauthgql::s_transferDocumentsPermission}, true)){
			errorMessage = TranslateTransferText(gqlRequest, QT_TRANSLATE_NOOP("CObjectCollectionControllerCompBase", "The user may not transfer documents of the organization"));
			response.errorMessage = errorMessage;
			return false;
		}
	}

	imtauthgql::ISpaceAccessProvider::SpaceAccess targetAccess;
	if (!m_spaceAccessProviderCompPtr->GetSpaceAccess(gqlRequest, targetTenantId, targetTenantType, targetAccess)){
		errorMessage = TranslateTransferText(gqlRequest, QT_TRANSLATE_NOOP("CObjectCollectionControllerCompBase", "The access to the target space could not be read. Try again."));
		return false;
	}

	if (!targetAccess.hasAccess){
		errorMessage = TranslateTransferText(gqlRequest, targetAccess.errorMessage.isEmpty() ? QByteArrayLiteral("The user has no access to the target space") : targetAccess.errorMessage.toUtf8());
		response.errorMessage = errorMessage;
		return false;
	}

	// An unbounded superuser needs no source-space reload; otherwise the source check is scoped too.
	if (sourceTenantType == imtbase::TT_ORGANIZATION && !hasSourceAccess && targetAccess.hasPermissionBoundary){
		if (!m_spaceAccessProviderCompPtr->GetSpaceAccess(gqlRequest, sourceTenantId, sourceTenantType, sourceAccess)){
			errorMessage = TranslateTransferText(gqlRequest, QT_TRANSLATE_NOOP("CObjectCollectionControllerCompBase", "The access to the organization could not be read. Try again."));
			return false;
		}
		hasSourceAccess = true;
		if (!sourceAccess.hasAccess){
			errorMessage = TranslateTransferText(gqlRequest, QT_TRANSLATE_NOOP("CObjectCollectionControllerCompBase", "The user may not transfer documents of the organization"));
			response.errorMessage = errorMessage;
			return false;
		}
	}

	if (hasSourceAccess && sourceAccess.hasPermissionBoundary){
		if (!targetAccess.hasPermissionBoundary){
			targetAccess.permissionBoundary = sourceAccess.permissionBoundary;
		}
		else{
			const QSet<QByteArray> sourceBoundary(sourceAccess.permissionBoundary.cbegin(), sourceAccess.permissionBoundary.cend());
			targetAccess.permissionBoundary.removeIf([&sourceBoundary](const QByteArray& permission){ return !sourceBoundary.contains(permission); });
		}
		targetAccess.hasPermissionBoundary = true;
	}
	if (hasSourceAccess && targetAccess.hasPermissionBoundary){
		if (!sourceAccess.hasPermissionBoundary){
			sourceAccess.permissionBoundary = targetAccess.permissionBoundary;
		}
		else{
			const QSet<QByteArray> targetBoundary(targetAccess.permissionBoundary.cbegin(), targetAccess.permissionBoundary.cend());
			sourceAccess.permissionBoundary.removeIf([&targetBoundary](const QByteArray& permission){ return !targetBoundary.contains(permission); });
		}
		sourceAccess.hasPermissionBoundary = true;
	}

	const bool hasTokenBoundary = hasRequestPermissionBoundary || targetAccess.hasPermissionBoundary || (hasSourceAccess && sourceAccess.hasPermissionBoundary);
	if (hasSourceAccess){
		AddImpliedSpacePermissions(gqlRequest, sourceTenantType, sourceAccess);
		const bool sourceIsBounded = hasRequestPermissionBoundary || sourceAccess.hasPermissionBoundary || targetAccess.hasPermissionBoundary;
		if ((!isSuperuser || sourceIsBounded) && !HoldsSpacePermissions(gqlRequest, sourceAccess, {imtauthgql::s_transferDocumentsPermission}, true)){
			errorMessage = TranslateTransferText(gqlRequest, QT_TRANSLATE_NOOP("CObjectCollectionControllerCompBase", "The user may not transfer documents of the organization"));
			response.errorMessage = errorMessage;
			return false;
		}
	}

	// As for any request: what the held permissions imply counts, here within the bound of the target space
	AddImpliedSpacePermissions(gqlRequest, targetTenantType, targetAccess);
	mayBypassPermissions = isSuperuser && !hasTokenBoundary;

	const QByteArrayList insertPermissions = m_commandPermissionsCompPtr.IsValid()
				? m_commandPermissionsCompPtr->GetCommandPermissions(QByteArrayLiteral("InsertNewObject"))
				: QByteArrayList();
	if (!mayBypassPermissions && !HoldsSpacePermissions(gqlRequest, targetAccess, insertPermissions, targetTenantType == imtbase::TT_ORGANIZATION)){
		errorMessage = TranslateTransferText(gqlRequest, QT_TRANSLATE_NOOP("CObjectCollectionControllerCompBase", "The user may not create documents of this kind in the target space"));
		response.errorMessage = errorMessage;
		return false;
	}

	return true;
}


// reimplemented (imtservergql::CGqlRepresentationDataControllerComp)

QJsonObject CObjectCollectionControllerCompBase::CreateInternalResponse(
			const imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	imtgql::CGqlParamObject gqlObject;
	int operationType = OT_UNKNOWN;
	if (!GetOperationFromRequest(gqlRequest, gqlObject, errorMessage, operationType)){
		return QJsonObject();
	}

	switch (operationType){
	case OT_NEW:
		return InsertObject(gqlRequest, errorMessage);
	case OT_GET:
		return GetObjectFromRequest(gqlRequest, errorMessage);
	case OT_UPDATE:
		return UpdateObject(gqlRequest, errorMessage);
	case OT_LIST:
		return GetObjectListFromRequest(gqlRequest, errorMessage);
	}

	if (m_documentShareManagerCompPtr.IsValid() && gqlRequest.GetCommandId() == sdl::V1_0::imtbase::CGetElementMetaInfoGqlRequest::GetCommandId()){
		return CreateElementMetaInfoResponse(gqlRequest, errorMessage);
	}

	return BaseClass::CreateInternalResponse(gqlRequest, errorMessage);
}


bool CObjectCollectionControllerCompBase::IsRequestSupported(const imtgql::CGqlRequest& gqlRequest) const
{
	if (!BaseClass::IsRequestSupported(gqlRequest)){
		return false;
	}

	const imtgql::CGqlParamObject* inputParamPtr = gqlRequest.GetParamObject(QByteArrayLiteral("input"));
	if (inputParamPtr == nullptr){
		return false;
	}

	if (m_collectionIdAttrPtr.IsValid() && !(*m_collectionIdAttrPtr).isEmpty()){
		const QByteArray collectionId = inputParamPtr->GetParamArgumentValue(QByteArrayLiteral("collectionId")).toByteArray();

		return *m_collectionIdAttrPtr == collectionId;
	}

	return true;
}


// reimplemented (imtgql::IGqlRequestExtractor)

istd::IChangeableUniquePtr CObjectCollectionControllerCompBase::ExtractObject(const imtgql::CGqlRequest& gqlRequest, QByteArray& newObjectId, QString& errorMessage) const
{
	return CreateObjectFromRequest(gqlRequest, newObjectId, errorMessage);
}


// protected methods

QStringList CObjectCollectionControllerCompBase::GetAccessSettingErrors() const
{
	const bool isTenantFilterEnabled = m_tenantFilterEnabledAttrPtr.IsValid() && *m_tenantFilterEnabledAttrPtr;
	// The attributes only: resolving the references here would create their components before they are needed
	const bool hasShareManager = m_documentShareManagerCompPtr.GetAttributePtr() != nullptr;
	const bool hasJournal = m_contractDocumentJournalCompPtr.GetAttributePtr() != nullptr;
	const bool hasTransfer = m_documentTenantTransferCompPtr.GetAttributePtr() != nullptr;
	const bool hasSpaceAccess = m_spaceAccessProviderCompPtr.GetAttributePtr() != nullptr;

	QStringList problems;
	if (!isTenantFilterEnabled && (hasShareManager || hasTransfer)){
		problems << QStringLiteral("the documents belong to organizations (DocumentShareManager or DocumentTenantTransfer is set), but TenantFilterEnabled is off: the lists are not restricted to the organization");
	}

	if (hasJournal && !hasShareManager){
		problems << QStringLiteral("ContractDocumentJournal is set without DocumentShareManager: there are no shares to record");
	}

	if (hasTransfer && !hasSpaceAccess){
		problems << QStringLiteral("DocumentTenantTransfer is set without SpaceAccessProvider: every transfer is refused");
	}

	if (hasSpaceAccess && !hasTransfer){
		problems << QStringLiteral("SpaceAccessProvider is set without DocumentTenantTransfer: every transfer is refused");
	}

	const QString collectionId = m_collectionIdAttrPtr.IsValid() ? QString::fromUtf8(*m_collectionIdAttrPtr) : QString();

	QStringList retVal;
	for (const QString& problem : std::as_const(problems)){
		retVal << QStringLiteral("Access to the collection '%1': %2").arg(collectionId, problem);
	}

	return retVal;
}


void CObjectCollectionControllerCompBase::ReplaceComplexFilterFields(imtbase::IComplexCollectionFilter& filter) const
{
	for (const imtbase::IComplexCollectionFilter::FieldInfo& info: filter.GetFields()){
		imtbase::IComplexCollectionFilter::FieldInfo* editableInfoPtr = filter.GetEditableFieldInfo(info.id);
		if (editableInfoPtr != nullptr){
			if (m_fieldReplacementMap.contains(editableInfoPtr->id)){
				editableInfoPtr->id = m_fieldReplacementMap[editableInfoPtr->id];
			}
		}
	}

	std::function<void (imtbase::IComplexCollectionFilter::FilterExpression&)> ProcessGroupFilter = [&](imtbase::IComplexCollectionFilter::FilterExpression& groupFilter){
		for (imtbase::IComplexCollectionFilter::FieldFilter& fieldFilter : groupFilter.fieldFilters){
			if (m_fieldReplacementMap.contains(fieldFilter.fieldId)){
				fieldFilter.fieldId = m_fieldReplacementMap[fieldFilter.fieldId];
			}
		}

		for (imtbase::IComplexCollectionFilter::FilterExpression& groupFilterItem : groupFilter.filterExpressions){
			ProcessGroupFilter(groupFilterItem);
		}
	};

	imtbase::IComplexCollectionFilter::FilterExpression fieldsFilter = filter.GetFilterExpression();
	ProcessGroupFilter(fieldsFilter);
	filter.SetFilterExpression(fieldsFilter);

	UpdateFieldsInfoFromHeaders(filter);
}


void CObjectCollectionControllerCompBase::UpdateFieldsInfoFromHeaders(imtbase::IComplexCollectionFilter& filter) const
{
	if (!m_headersProviderCompPtr.IsValid()){
		return;
	}

	imtcol::ICollectionHeadersProvider::HeaderIds headerIds = m_headersProviderCompPtr->GetHeaderIds();
	for (const QByteArray& headerId : headerIds){
		imtcol::ICollectionHeadersProvider::HeaderInfo headerInfo;
		if (m_headersProviderCompPtr->GetHeaderInfo(headerId, headerInfo)){
			imtbase::IComplexCollectionFilter::FieldInfo* fieldInfoPtr = filter.GetEditableFieldInfo(headerId);
			if (fieldInfoPtr != nullptr){
				if (headerInfo.filterable){
					if (!(fieldInfoPtr->metaInfo.flags & imtbase::IComplexCollectionFilter::SO_TEXT_FILTER)){
						fieldInfoPtr->metaInfo.flags |= imtbase::IComplexCollectionFilter::SO_TEXT_FILTER;
					}
				}

				if (headerInfo.sortable){
					if (!(fieldInfoPtr->metaInfo.flags & imtbase::IComplexCollectionFilter::SO_SORT)){
						fieldInfoPtr->metaInfo.flags |= imtbase::IComplexCollectionFilter::SO_SORT;
					}
				}

				if (headerInfo.fieldType == imtcol::ICollectionHeadersProvider::FT_ARRAY){
					fieldInfoPtr->metaInfo.type = imtbase::IComplexCollectionFilter::FT_ARRAY;
				}
			}
		}
	}
}


bool CObjectCollectionControllerCompBase::GetOperationFromRequest(
			const imtgql::CGqlRequest& gqlRequest,
			imtgql::CGqlParamObject& /*gqlObject*/,
			QString& /*errorMessage*/,
			int& operationType) const
{
	if (IsCollectionSchemaCommand(gqlRequest.GetCommandId())){
		return true;
	}

	const imtgql::CGqlFieldObject& fields = gqlRequest.GetFields();

	const QByteArrayList ids = fields.GetFieldIds();
	for (const QByteArray& fieldId: ids){
		if (fieldId == "items"){
			operationType = OT_LIST;
			break;
		}
		if (fieldId == "item"){
			operationType = OT_GET;
			break;
		}
		if (fieldId == "addedNotification"){
			operationType = OT_NEW;
			break;
		}
		if (fieldId == "updatedNotification"){
			operationType = OT_UPDATE;
			break;
		}
	}

	return true;
}


QByteArray CObjectCollectionControllerCompBase::GetObjectIdFromInputParams(const imtgql::CGqlParamObject& inputParams) const
{
	QByteArray retVal;

	if (inputParams.GetParamIds().contains(QByteArrayLiteral("id"))){
		retVal = inputParams.GetParamArgumentValue(QByteArrayLiteral("id")).toByteArray();
	}
	else if(inputParams.GetParamIds().contains(QByteArrayLiteral("input"))){
		const imtgql::CGqlParamObject* inputObject = inputParams.GetParamArgumentObjectPtr(QByteArrayLiteral("input"));
		if (inputObject != nullptr){
			return GetObjectIdFromInputParams(*inputObject);
		}
	}

	return retVal;
}


QByteArray CObjectCollectionControllerCompBase::GetObjectIdFromRequest(const imtgql::CGqlRequest& gqlRequest) const
{
	return GetObjectIdFromInputParams(gqlRequest.GetParams());
}


QJsonObject CObjectCollectionControllerCompBase::GetObjectFromRequest(
			const imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	if (!m_objectCollectionCompPtr.IsValid()){
		errorMessage = QStringLiteral("Unable to get data object. Error: Attribute 'm_objectCollectionCompPtr' was not set").toUtf8();
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");

		return QJsonObject();
	}

	const imtgql::CGqlParamObject* inputParamPtr = gqlRequest.GetParamObject("input");
	if (inputParamPtr == nullptr){
		errorMessage = QStringLiteral("Unable to get data object. Error: GraphQL input params is invalid.").toUtf8();
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");

		return QJsonObject();
	}

	QByteArray objectId = inputParamPtr->GetParamArgumentValue("id").toByteArray();
	QByteArray objectTypeId = GetObjectTypeIdFromRequest(gqlRequest);

	if (!CheckObjectAccess(gqlRequest, {objectId}, imtauth::IDocumentShareInfo::DAL_VIEW, errorMessage)){
		return QJsonObject();
	}

	// Read before the data: a change made in between makes the revision outdated and not the data
	const bool isRevisionRequested = inputParamPtr->GetParamArgumentValue(s_includeSourceRevisionFieldId).toBool();
	const imtbase::IUpdateRevisionBase::RevisionState revisionState = isRevisionRequested ? GetStoredRevisionState(objectId) : imtbase::IUpdateRevisionBase::RevisionState();

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!m_objectCollectionCompPtr->GetObjectData(objectId, dataPtr)){
		errorMessage = QStringLiteral("Unable to get document. Error: Document does not exists");
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");

		return QJsonObject();
	}

	QJsonObject rootObj;
	QJsonObject dataObj;

	if (!CreateRepresentationFromObject(*dataPtr, objectTypeId, gqlRequest, dataObj, errorMessage)){
		if (errorMessage.isEmpty()){
			errorMessage = QStringLiteral("Unable create object representation for the object with ID: '%1'.").arg(objectId);
		}

		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");

		return QJsonObject();
	}

	const QByteArray sourceRevision = isRevisionRequested ? CreateSourceRevision(objectId, revisionState) : QByteArray();
	if (!sourceRevision.isEmpty()){
		dataObj.insert(QString::fromUtf8(s_sourceRevisionFieldId), QString::fromUtf8(sourceRevision));
	}

	rootObj.insert(QStringLiteral("data"), dataObj);
	return rootObj;
}


QByteArray CObjectCollectionControllerCompBase::CreateSourceRevision(const QByteArray& /*objectId*/, const imtbase::IUpdateRevisionBase::RevisionState& revisionState) const
{
	if (!revisionState.IsValid()){
		return QByteArray();
	}

	return QByteArray::number(revisionState.currentRevision) + '.' + QByteArray::number(revisionState.lastRevision);
}


imtbase::IUpdateRevisionBase::RevisionState CObjectCollectionControllerCompBase::GetStoredRevisionState(const QByteArray& objectId) const
{
	imtbase::IUpdateRevisionBase::RevisionState retVal;

	const auto* providerPtr = dynamic_cast<const imtbase::IRevisionStateProvider*>(m_objectCollectionCompPtr.GetPtr());
	if (objectId.isEmpty() || providerPtr == nullptr || !providerPtr->GetRevisionState(objectId, retVal)){
		return imtbase::IUpdateRevisionBase::RevisionState();
	}

	return retVal;
}


QJsonObject CObjectCollectionControllerCompBase::InsertObject(
			const imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	if (!m_objectCollectionCompPtr.IsValid()){
		errorMessage = QT_TR_NOOP("Internal error");
		SendErrorMessage(0, "Internal error", "Object collection controller");

		return QJsonObject();
	}

	const imtgql::CGqlParamObject* gqlInputParamPtr = gqlRequest.GetParamObject("input");
	if (gqlInputParamPtr == nullptr){
		errorMessage = QStringLiteral("Unable to insert an object. GraphQL input params is invalid.");
		SendErrorMessage(0, errorMessage, "Object collection controller");

		return QJsonObject();
	}

	QByteArray typeId = GetObjectTypeIdFromRequest(gqlRequest);
	QString name = GetObjectNameFromRequest(gqlRequest);
	QString description = gqlInputParamPtr->GetParamArgumentValue("description").toString();

	if (typeId.isEmpty()){
		// A collection of one type stores the object as that type: a "DocumentInfo" row of a typed collection cannot be read back
		const iprm::IOptionsList* typesPtr = m_objectCollectionCompPtr->GetObjectTypesInfo();
		typeId = (typesPtr != nullptr && typesPtr->GetOptionsCount() == 1) ? typesPtr->GetOptionId(0) : QByteArrayLiteral("DocumentInfo");
	}

	QByteArray objectId;
	const imtgql::CGqlParamObject* inputParamPtr = gqlRequest.GetParamObject("input");
	if (inputParamPtr != nullptr){
		objectId = inputParamPtr->GetParamArgumentValue("id").toByteArray();
	}

	// The checks of the new object, e.g. of a number that must be unique, and its write are one step
	QMutexLocker writeLocker(&GetWriteMutex(*m_collectionIdAttrPtr));

	QByteArray objectIdFromRepresentation;
	istd::IChangeableUniquePtr newObjectPtr = CreateObjectFromRequest(gqlRequest, objectIdFromRepresentation, errorMessage);
	if (!newObjectPtr.IsValid()){
		SendErrorMessage(0, errorMessage, "Object collection controller");

		return QJsonObject();
	}

	if (!objectIdFromRepresentation.isEmpty()){
		objectId = objectIdFromRepresentation;
	}

	if (!objectId.isEmpty()){
		imtcol::CObjectIdFilter objectIdFilter;
		objectIdFilter.SetObjectIds({ objectId });
		objectIdFilter.SetConditionType(imtcol::IObjectIdFilter::CT_IN);

		iprm::CParamsSet filterParams;
		filterParams.SetEditableParameter(imtcol::IObjectIdFilter::PARAM_ID, &objectIdFilter);

		// Not GetElementsCount(): a database collection answers a failed query with zero.
		ilog::CMessageContainer log;
		imtbase::ICollectionInfo::Ids existingIds = m_objectCollectionCompPtr->GetElementIds(0, 1, &filterParams, &log);
		if (log.GetWorstCategory() >= istd::IInformationProvider::IC_ERROR){
			errorMessage = QStringLiteral("Unable to check whether an object with ID: '%1' exists").arg(objectId);
			SendErrorMessage(0, errorMessage, "Object collection controller");

			return QJsonObject();
		}

		/**
			A collection that returns another object does not apply the filter, so the proposed ID may come later in it:
			all its IDs are read.
		*/
		if (!existingIds.isEmpty() && !existingIds.contains(objectId)){
			existingIds = m_objectCollectionCompPtr->GetElementIds();
		}

		if (existingIds.contains(objectId)){
			errorMessage = QStringLiteral("Object with ID: '%1' already exists").arg(objectId);
			SendErrorMessage(0, errorMessage, "Object collection controller");

			return QJsonObject();
		}
	}

	istd::TDelPtr<imtbase::IOperationContext> operationContextPtr(CreateInsertOperationContext(gqlRequest, objectId, newObjectPtr.GetPtr()));

	QByteArray newObjectId = m_objectCollectionCompPtr->InsertNewObject(typeId, name, description, newObjectPtr.GetPtr(), objectId, nullptr, nullptr, operationContextPtr.GetPtr());
	if (newObjectId.isEmpty()){
		errorMessage = imtbase::GetWriteFailureMessage(*m_objectCollectionCompPtr, QStringLiteral("Error when creating a new object. Object-ID: '%1'.").arg(objectId));
		SendErrorMessage(0, errorMessage, "Object collection controller");

		return QJsonObject();
	}

	CreateUserActionLog(objectId, typeId, imtauth::IUserRecentAction::s_createActionTypeId, gqlRequest);

	sdl::V1_0::imtbase::CAddedNotificationPayload response;
	response.id = newObjectId;

	const QByteArray sourceRevision = CreateSourceRevision(newObjectId, GetStoredRevisionState(newObjectId));
	if (!sourceRevision.isEmpty()){
		response.sourceRevision = QString::fromUtf8(sourceRevision);
	}

	QJsonObject rootObj;
	QJsonObject dataObj;

	if (!response.WriteToJsonObject(dataObj)){
		errorMessage = QStringLiteral("Unable to insert object '%1'. Error: Unable to write notification data to the model").arg(newObjectId);
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");
		return QJsonObject();
	}

	rootObj.insert(QStringLiteral("data"), dataObj);
	return rootObj;
}


QJsonObject CObjectCollectionControllerCompBase::UpdateObject(
			const imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	if (!m_objectCollectionCompPtr.IsValid()){
		errorMessage = QStringLiteral("Unable to update an object. Internal error.");
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");

		return QJsonObject();
	}

	const imtgql::CGqlParamObject* inputParamPtr = gqlRequest.GetParamObject("input");
	if (inputParamPtr == nullptr){
		errorMessage = QStringLiteral("Unable to update an object. GraphQL input params is invalid.");
		SendErrorMessage(0, errorMessage, "Object collection controller");

		return QJsonObject();
	}

	if (!inputParamPtr->ContainsParam("id")){
		errorMessage = "Bad request. Unable to update object. Parameter 'id' missing.";

		return QJsonObject();
	}

	QByteArray objectId = inputParamPtr->GetParamArgumentValue("id").toByteArray();
	QString name = GetObjectNameFromRequest(gqlRequest);
	QString description = inputParamPtr->GetParamArgumentValue("description").toString();

	if (!CheckObjectAccess(gqlRequest, {objectId}, imtauth::IDocumentShareInfo::DAL_EDIT, errorMessage)){
		return QJsonObject();
	}

	// The checks of the change and its write are one step
	QMutexLocker writeLocker(&GetWriteMutex(*m_collectionIdAttrPtr));

	// The client tells the revision its data was made from: saving it over a newer one would undo the change of another user
	const QByteArray sourceRevision = inputParamPtr->GetParamArgumentValue(s_sourceRevisionFieldId).toByteArray();
	imtbase::IUpdateRevisionBase::RevisionState revisionBase;
	if (!sourceRevision.isEmpty()){
		revisionBase = GetStoredRevisionState(objectId);
		if (CreateSourceRevision(objectId, revisionBase) != sourceRevision){
			errorMessage = QStringLiteral("The document was changed in the meantime, for example by another user. Close it without saving, open it again and repeat your changes.");

			return QJsonObject();
		}
	}

	imtbase::IObjectCollection::DataPtr savedObjectPtr;
	if (!m_objectCollectionCompPtr->GetObjectData(objectId, savedObjectPtr)){
		errorMessage = QStringLiteral("Unable to find object with id '%1'").arg(objectId);

		return QJsonObject();
	}

	Q_ASSERT(savedObjectPtr.IsValid());

	if (!UpdateObjectFromRequest(gqlRequest, *savedObjectPtr, errorMessage)){
		if (errorMessage.isEmpty()){
			errorMessage = QStringLiteral("Can't update object in the collection: '%1'").arg(objectId);
		}

		return QJsonObject();
	}

	istd::TDelPtr<imtbase::IOperationContext> operationContextPtr = nullptr;
	if (m_operationContextControllerCompPtr.IsValid()){
		operationContextPtr = m_operationContextControllerCompPtr->CreateOperationContext("Update", objectId, savedObjectPtr.GetPtr());
	}

	// The storage refuses the write if the object is changed after the check above
	auto* updateContextPtr = dynamic_cast<imtbase::COperationContext*>(operationContextPtr.GetPtr());
	if (revisionBase.IsValid() && updateContextPtr != nullptr){
		updateContextPtr->SetUpdateRevisionBase(revisionBase);
	}

	if (!m_objectCollectionCompPtr->SetObjectData(objectId, *savedObjectPtr.GetPtr(), istd::IChangeable::CM_WITHOUT_REFS, operationContextPtr.GetPtr())){
		errorMessage = imtbase::GetWriteFailureMessage(*m_objectCollectionCompPtr, QStringLiteral("Can not update object: '%1'").arg(objectId));
		SendErrorMessage(0, errorMessage, "Object collection controller");

		return QJsonObject();
	}

	// The revision written here and not the one that is stored now: another user can have replaced it already
	const imtbase::IUpdateRevisionBase::RevisionState storedRevision = GetStoredRevisionState(objectId);
	imtbase::IUpdateRevisionBase::RevisionState writtenRevision = storedRevision;
	if (revisionBase.IsValid() && storedRevision != revisionBase){
		writtenRevision = revisionBase;
		++writtenRevision.lastRevision;
		writtenRevision.currentRevision = writtenRevision.lastRevision;
	}

	if (name.length() > 0){
		QString currentName = m_objectCollectionCompPtr->GetElementInfo(objectId, imtbase::ICollectionInfo::EIT_NAME).toString();
		if (currentName != name){
			if (m_objectCollectionCompPtr->SetElementName(objectId, name) && !IsChangeRecorded(operationContextPtr.GetPtr(), "Name")){
				CreateElementAttributeHistoryEntry(objectId, "Rename", "Name", QT_TRANSLATE_NOOP("Attribute", "Name"), currentName, name);
			}
		}
	}

	QString currentDescription = m_objectCollectionCompPtr->GetElementInfo(objectId, imtbase::ICollectionInfo::EIT_DESCRIPTION).toString();
	if (currentDescription != description){
		if (m_objectCollectionCompPtr->SetElementDescription(objectId, description) && !IsDescriptionStoredInDocument()
					&& !IsChangeRecorded(operationContextPtr.GetPtr(), "Description")){
			CreateElementAttributeHistoryEntry(objectId, "", "Description", QT_TRANSLATE_NOOP("Attribute", "Description"), currentDescription, description);
		}
	}

	QByteArray typeId = m_objectCollectionCompPtr->GetObjectTypeId(objectId);
	CreateUserActionLog(objectId, typeId, imtauth::IUserRecentAction::s_updateActionTypeId, gqlRequest);

	// The name and the description may have made their own revisions
	const qint64 attributeRevisions = GetStoredRevisionState(objectId).lastRevision - storedRevision.lastRevision;
	if (attributeRevisions > 0){
		writtenRevision.lastRevision += attributeRevisions;
		writtenRevision.currentRevision = writtenRevision.lastRevision;
	}

	sdl::V1_0::imtbase::CUpdatedNotificationPayload response;
	response.id = objectId;

	const QByteArray newSourceRevision = CreateSourceRevision(objectId, writtenRevision);
	if (!newSourceRevision.isEmpty()){
		response.sourceRevision = QString::fromUtf8(newSourceRevision);
	}

	QJsonObject rootObj;
	QJsonObject dataObj;

	if (!response.WriteToJsonObject(dataObj)){
		errorMessage = QStringLiteral("Unable to update object '%1'. Error: Unable to write notification data to the model").arg(objectId);
		return QJsonObject();
	}

	rootObj.insert(QStringLiteral("data"), dataObj);
	return rootObj;
}


QJsonObject CObjectCollectionControllerCompBase::RenameObject(
			const imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	if (!m_objectCollectionCompPtr.IsValid()){
		errorMessage = QStringLiteral("Unable to rename object. Component reference 'ObjectCollection' was not set");
		SendCriticalMessage(0, errorMessage);

		return QJsonObject();
	}

	const imtgql::CGqlParamObject* inputParamPtr = gqlRequest.GetParamObject("input");
	if (inputParamPtr == nullptr){
		errorMessage = QStringLiteral("Unable to rename object. GraphQL input params is invalid.");
		SendErrorMessage(0, errorMessage, "Object collection controller");

		return QJsonObject();
	}

	QByteArray objectId = inputParamPtr->GetParamArgumentValue("id").toByteArray();
	QString newName = inputParamPtr->GetParamArgumentValue("newName").toString();

	if (!CheckObjectAccess(gqlRequest, {objectId}, imtauth::IDocumentShareInfo::DAL_EDIT, errorMessage)){
		return QJsonObject();
	}

	const QString oldName = m_objectCollectionCompPtr->GetElementInfo(objectId, imtbase::ICollectionInfo::EIT_NAME).toString();

	if (!m_objectCollectionCompPtr->SetElementName(objectId, newName)){
		errorMessage = QStringLiteral("Unable to set name '%1' for element with ID: '%2'").arg(newName, objectId);
		SendErrorMessage(0, errorMessage, "Object collection controller");

		return QJsonObject();
	}

	CreateElementAttributeHistoryEntry(objectId, "Rename", "Name", QT_TRANSLATE_NOOP("Attribute", "Name"), oldName, newName);

	QJsonObject rootObj;
	QJsonObject dataObj;

	dataObj.insert(QStringLiteral("id"), QJsonValue::fromVariant(objectId));
	dataObj.insert(QStringLiteral("name"), newName);

	rootObj.insert(QStringLiteral("data"), dataObj);
	return rootObj;
}


QJsonObject CObjectCollectionControllerCompBase::SetObjectDescription(
			const imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	if (!m_objectCollectionCompPtr.IsValid()){
		errorMessage = QStringLiteral("Unable to set the object description. Component reference 'ObjectCollection' was not set");
		SendCriticalMessage(0, errorMessage);

		return QJsonObject();
	}

	const imtgql::CGqlParamObject* inputParamPtr = gqlRequest.GetParamObject("input");
	if (inputParamPtr == nullptr){
		errorMessage = QStringLiteral("Unable to set description for object. GraphQL input params is invalid.");
		SendErrorMessage(0, errorMessage, "Object collection controller");

		return QJsonObject();
	}

	QByteArray objectId = inputParamPtr->GetParamArgumentValue("id").toByteArray();
	QString description = inputParamPtr->GetParamArgumentValue("description").toString();

	if (!CheckObjectAccess(gqlRequest, {objectId}, imtauth::IDocumentShareInfo::DAL_EDIT, errorMessage)){
		return QJsonObject();
	}

	const QString oldDescription = m_objectCollectionCompPtr->GetElementInfo(objectId, imtbase::ICollectionInfo::EIT_DESCRIPTION).toString();

	if (!m_objectCollectionCompPtr->SetElementDescription(objectId, description)){
		errorMessage = QStringLiteral("Unable to set description '%1' for element with ID: '%2'").arg(description, objectId);
		SendErrorMessage(0, errorMessage, "Object collection controller");

		return QJsonObject();
	}

	if (!IsDescriptionStoredInDocument()){
		CreateElementAttributeHistoryEntry(objectId, "", "Description", QT_TRANSLATE_NOOP("Attribute", "Description"), oldDescription, description);
	}

	QJsonObject rootObj;
	QJsonObject dataObj;

	dataObj.insert(QStringLiteral("id"), QJsonValue::fromVariant(objectId));
	dataObj.insert(QStringLiteral("description"), description);

	rootObj.insert(QStringLiteral("data"), dataObj);
	return rootObj;
}


QJsonObject CObjectCollectionControllerCompBase::GetObjectListFromRequest(
			const imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	if (!m_objectCollectionCompPtr.IsValid()){
		errorMessage = QStringLiteral("Unable to list objects. Component reference 'ObjectCollection' was not set");
		SendCriticalMessage(0, errorMessage);

		return QJsonObject();
	}

	QJsonObject rootObj;
	QJsonObject dataObj;

	iprm::CParamsSet filterParams;

	int offset = 0;
	int count = -1;

	const imtgql::CGqlParamObject* viewParamsPtr = nullptr;
	const imtgql::CGqlParamObject* selectionParamsPtr = nullptr;
	const imtgql::CGqlParamObject* inputParamsPtr = gqlRequest.GetParamObject("input");
	if (inputParamsPtr != nullptr){
		viewParamsPtr = inputParamsPtr->GetParamArgumentObjectPtr("viewParams");
		selectionParamsPtr = inputParamsPtr->GetParamArgumentObjectPtr("selectionParams");
	}

	// The access filters are set without view parameters too: else a list without them shows the objects of all organizations
	if (viewParamsPtr != nullptr){
		offset = viewParamsPtr->GetParamArgumentValue("offset").toInt();
		count = viewParamsPtr->GetParamArgumentValue("count").toInt();

		PrepareFilters(gqlRequest, *viewParamsPtr, filterParams);
	}
	else{
		// The offset and the count are arguments of the input, with or without the selection parameters
		if (inputParamsPtr != nullptr && inputParamsPtr->ContainsParam("offset")){
			offset = inputParamsPtr->GetParamArgumentValue("offset").toInt();
		}

		if (inputParamsPtr != nullptr && inputParamsPtr->ContainsParam("count")){
			count = inputParamsPtr->GetParamArgumentValue("count").toInt();
		}

		if (selectionParamsPtr != nullptr){
			PrepareFilters(gqlRequest, *selectionParamsPtr, filterParams);
		}
		else{
			PrepareFilters(gqlRequest, imtgql::CGqlParamObject(), filterParams);
		}
	}

	if (count == 0){
		count = -1;
	}

	istd::TDelPtr<imtbase::IObjectCollectionIterator> objectCollectionIterator(
		m_objectCollectionCompPtr->CreateObjectCollectionIterator(QByteArray(), offset, count, &filterParams));
	if (objectCollectionIterator == nullptr){
		errorMessage = QStringLiteral("Object collection iterator creation failed");
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");

		return QJsonObject();
	}

	// GetElementsCount() returns the total count across all pages,
	// not just the number of records in the current page.
	int elementsCount = objectCollectionIterator->GetElementsCount();

	int pagesCount = std::ceil(elementsCount / (double)count);
	if (pagesCount <= 0){
		pagesCount = 1;
	}

	QJsonObject notificationObj;
	notificationObj.insert(QStringLiteral("pagesCount"), pagesCount);
	notificationObj.insert(QStringLiteral("totalCount"), elementsCount);
	dataObj.insert(QStringLiteral("notification"), notificationObj);

	QJsonArray itemsArray;

	const GqlItemSetupContext setupContext = CreateGqlItemSetupContext(gqlRequest, errorMessage);
	if (!errorMessage.isEmpty()){
		return QJsonObject();
	}

	// The access the shares give is computed for the organization and the user of the request, once for the list
	istd::TDelPtr<imtauth::CTenantFilterParam> sharingFilterPtr(m_documentShareManagerCompPtr.IsValid() ? imtauthgql::CreateTenantFilterParam(gqlRequest) : nullptr);

	QByteArrayList itemObjectIds;
	while (objectCollectionIterator->Next()){
		QJsonObject itemObj;
		if (!SetupGqlItemWithContext(gqlRequest, setupContext, itemObj, objectCollectionIterator.GetPtr(), errorMessage)){
			SendWarningMessage(0, errorMessage, "CObjectCollectionControllerCompBase");
			errorMessage.clear();

			continue;
		}

		if (m_documentShareManagerCompPtr.IsValid()){
			SetupSharingInfo(sharingFilterPtr.GetPtr(), objectCollectionIterator->GetObjectId(), itemObj);
		}

		itemsArray.append(itemObj);
		itemObjectIds.append(objectCollectionIterator->GetObjectId());
	}

	SetupSystemDocumentInfo(gqlRequest, itemObjectIds, itemsArray);
	dataObj.insert(QStringLiteral("items"), itemsArray);

	rootObj.insert(QStringLiteral("data"), dataObj);
	return rootObj;
}


QJsonObject CObjectCollectionControllerCompBase::GetElementsCount(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const
{
	if (!m_objectCollectionCompPtr.IsValid()){
		errorMessage = QStringLiteral("Unable to get the element count. Component reference 'ObjectCollection' was not set");
		SendCriticalMessage(0, errorMessage);

		return QJsonObject();
	}

	const imtgql::CGqlParamObject* inputParamsPtr = gqlRequest.GetParamObject("input");
	if (inputParamsPtr == nullptr){
		errorMessage = QStringLiteral("Unable to rename object. GraphQL input params is invalid.");
		SendErrorMessage(0, errorMessage, "Object collection controller");

		return QJsonObject();
	}

	iprm::CParamsSet filterParams;
	const imtgql::CGqlParamObject* viewParamsPtr = inputParamsPtr->GetParamArgumentObjectPtr("viewParams");
	const imtgql::CGqlParamObject* selectionParamsPtr = inputParamsPtr->GetParamArgumentObjectPtr("selectionParams");
	if (viewParamsPtr != nullptr){
		PrepareFilters(gqlRequest, *viewParamsPtr, filterParams);
	}
	else if (selectionParamsPtr != nullptr){
		PrepareFilters(gqlRequest, *selectionParamsPtr, filterParams);
	}
	else{
		PrepareFilters(gqlRequest, imtgql::CGqlParamObject(), filterParams);
	}

	int elementsCount = m_objectCollectionCompPtr->GetElementsCount(&filterParams);

	QJsonObject rootObj;
	QJsonObject dataObj;
	dataObj.insert(QStringLiteral("itemsCount"), elementsCount);

	rootObj.insert(QStringLiteral("data"), dataObj);
	return rootObj;
}


QJsonObject CObjectCollectionControllerCompBase::DeleteObject(
	const imtgql::CGqlRequest& gqlRequest,
	QString& errorMessage) const
{
	if (!m_objectCollectionCompPtr.IsValid()){
		errorMessage = QStringLiteral("Unable to remove the object from the collection. Component reference 'ObjectCollection' was not set");
		SendCriticalMessage(0, errorMessage);

		return QJsonObject();
	}

	imtbase::ICollectionInfo::Ids objectIds = ExtractObjectIdsForRemoval(gqlRequest, errorMessage);
	if (!errorMessage.isEmpty()){
		return QJsonObject();
	}

	if (!CheckObjectAccess(gqlRequest, objectIds, imtauth::IDocumentShareInfo::DAL_OWNER, errorMessage)){
		return QJsonObject();
	}

	istd::TDelPtr<imtbase::IOperationContext> operationContextPtr = nullptr;
	if (m_operationContextControllerCompPtr.IsValid()){
		operationContextPtr = m_operationContextControllerCompPtr->CreateOperationContext("Remove", objectIds.toList().join(';'));
	}

	if (!m_objectCollectionCompPtr->RemoveElements(objectIds, operationContextPtr.GetPtr())){
		errorMessage = QStringLiteral("Can't remove object with ID: '%1'").arg(objectIds.toList().join(';'));
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");

		return QJsonObject();
	}

	sdl::V1_0::imtbase::CRemovedNotificationPayload response;
	response.elementIds.Emplace();
	response.elementIds->FromList(objectIds);

	QJsonObject rootObj;
	QJsonObject dataObj;

	if (!response.WriteToJsonObject(dataObj)){
		errorMessage = QStringLiteral("Unable to delete object '%1'. Error: Unable to write notification data to the model").arg(objectIds.toList().join(';'));
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");
		return QJsonObject();
	}

	rootObj.insert(QStringLiteral("data"), dataObj);
	return rootObj;
}


QJsonObject CObjectCollectionControllerCompBase::GetMetaInfo(
			const imtgql::CGqlRequest& /*gqlRequest*/,
			QString& /*errorMessage*/) const
{
	return QJsonObject();
}


QJsonObject CObjectCollectionControllerCompBase::GetInfo(
			const imtgql::CGqlRequest& /*gqlRequest*/,
			QString& /*errorMessage*/) const
{
	return QJsonObject();
}


QJsonObject CObjectCollectionControllerCompBase::GetDataMetaInfo(
			const imtgql::CGqlRequest& /*gqlRequest*/,
			QString& /*errorMessage*/) const
{
	return QJsonObject();
}


QJsonObject CObjectCollectionControllerCompBase::GetObjectTypeId(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const
{
	if (!m_objectCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'ObjectCollection' was not set", "CObjectCollectionControllerCompBase");
		return QJsonObject();
	}

	const imtgql::CGqlParamObject* inputParamPtr = gqlRequest.GetParamObject("input");
	if (inputParamPtr == nullptr){
		errorMessage = QT_TR_NOOP("Unable to import the object. GQL input params is invalid.");
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");
		return QJsonObject();
	}

	QByteArray objectId = inputParamPtr->GetParamArgumentValue("id").toByteArray();

	QByteArray typeId = m_objectCollectionCompPtr->GetObjectTypeId(objectId);

	QJsonObject rootObj;
	rootObj.insert(QStringLiteral("typeId"), QJsonValue::fromVariant(typeId));

	return rootObj;
}


QJsonObject CObjectCollectionControllerCompBase::ImportObject(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const
{
	if (!m_objectCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'ObjectCollection' was not set", "CObjectCollectionControllerCompBase");
		return QJsonObject();
	}

	const imtgql::CGqlParamObject* inputParamPtr = gqlRequest.GetParamObject("input");
	if (inputParamPtr == nullptr){
		errorMessage = QT_TR_NOOP("Unable to import the object. GQL input params is invalid.");
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");
		return QJsonObject();
	}

	QByteArray objectData = inputParamPtr->GetParamArgumentValue("fileData").toByteArray();
	QByteArray data = QByteArray::fromBase64(objectData);
	QByteArray typeId = inputParamPtr->GetParamArgumentValue("typeId").toByteArray();
	QString mimeType = inputParamPtr->GetParamArgumentValue("mimeType").toString();
	QString name = inputParamPtr->GetParamArgumentValue("name").toString();
	QString description = inputParamPtr->GetParamArgumentValue("description").toString();

	int index = GetMimeTypeIndex(mimeType);
	if (index < 0){
		errorMessage = "Mime type is invalid";
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");
		return QJsonObject();
	}
	if (index >= m_importExportObjectFactCompPtr.GetCount()){
		errorMessage = "Import/Export object factory index out of range";
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");
		return QJsonObject();
	}
	if (index >= m_filePersistenceCompPtr.GetCount()){
		errorMessage = "File persistence index out of range";
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");
		return QJsonObject();
	}

	istd::IChangeableUniquePtr objectPersistenceInstancePtr = m_importExportObjectFactCompPtr.CreateInstance(index);
	if (!objectPersistenceInstancePtr.IsValid()){
		errorMessage = QStringLiteral("Unable to import object to the collection. Error: Object instance is invalid");
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");

		return QJsonObject();
	}

	imtbase::CMimeType mime;
	if (!mime.FromString(mimeType)){
		errorMessage = QStringLiteral("Unable to parse mime type");
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");

		return QJsonObject();
	}

	QString extension = GetExtensionFromMimeType(mime);

	QTemporaryDir tempDir;
	QString filePathTmp = tempDir.path() + "/" + QUuid::createUuid().toString(QUuid::WithoutBraces) + "." + extension;

	QFile file(filePathTmp);
	if (!file.open(QIODevice::WriteOnly)){
		SendErrorMessage(0, QStringLiteral("Unable to open file with name '%1'").arg(filePathTmp), "CObjectCollectionControllerCompBase");
		return QJsonObject();
	}

	file.write(data);
	file.close();

	if (m_filePersistenceCompPtr[index]->LoadFromFile(*objectPersistenceInstancePtr.GetPtr(), filePathTmp) != ifile::IFilePersistence::OS_OK){
		errorMessage = QStringLiteral("The file cannot be read. It is damaged or was not exported from this catalog. Please choose another file.");
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");
		QFile::remove(filePathTmp);

		return QJsonObject();
	}

	QByteArray objectUuid = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	imtbase::IIdentifiable* identifiableObjectPtr = dynamic_cast<imtbase::IIdentifiable*>(objectPersistenceInstancePtr.GetPtr());
	if (identifiableObjectPtr != nullptr){
		objectUuid = identifiableObjectPtr->GetObjectUuid();
	}

	imtbase::IObjectCollection::DataPtr existingDataPtr;
	if (m_objectCollectionCompPtr->GetObjectData(objectUuid, existingDataPtr)){
		errorMessage = QStringLiteral("Unable to import object with ID: '%1' to the collection. Error: The object already exists inside the collection").arg(objectUuid);
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");
		QFile::remove(filePathTmp);

		return QJsonObject();
	}

	int typeIdIndex = GetObjectTypeIdIndex(typeId);
	Q_ASSERT_X(typeIdIndex >= 0, "Type ID is invalid", "CObjectCollectionControllerCompBase");

	istd::IChangeableUniquePtr collectionObjectInstancePtr = m_objectFactCompPtr.CreateInstance(typeIdIndex);
	if (!collectionObjectInstancePtr.IsValid()){
		errorMessage = QStringLiteral("Unable to import object to the collection. Error: Object instance is invalid");
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");

		return QJsonObject();
	}

	if (!ConvertObject(*objectPersistenceInstancePtr.GetPtr(), *collectionObjectInstancePtr.GetPtr(), errorMessage)){
		if (errorMessage.isEmpty()){
			errorMessage = QStringLiteral("Unable to import object to the collection. Error: Object conversion failed");
		}
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");

		return QJsonObject();
	}

	if (!PrepareImportedObject(gqlRequest, *collectionObjectInstancePtr.GetPtr(), errorMessage)){
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");
		QFile::remove(filePathTmp);

		return QJsonObject();
	}

	// An import is an insertion: it is checked as one
	if (!CheckObjectData(gqlRequest, QByteArray(), *collectionObjectInstancePtr.GetPtr(), errorMessage)){
		QFile::remove(filePathTmp);

		return QJsonObject();
	}

	istd::TDelPtr<imtbase::IOperationContext> operationContextPtr(CreateInsertOperationContext(gqlRequest, objectUuid, collectionObjectInstancePtr.GetPtr()));
	QByteArray retVal = m_objectCollectionCompPtr->InsertNewObject(typeId, name, description, collectionObjectInstancePtr.GetPtr(), objectUuid, nullptr, nullptr, operationContextPtr.GetPtr());
	if (retVal.isEmpty()){
		errorMessage = QStringLiteral("Unable to import object with ID: '%1' to the collection. Error: The object could not be inserted into the collection").arg(objectUuid);
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");
		QFile::remove(filePathTmp);

		return QJsonObject();
	}

	QJsonObject rootObj;
	rootObj.insert(QStringLiteral("id"), QJsonValue::fromVariant(objectUuid));
	rootObj.insert(QStringLiteral("status"), QStringLiteral("ok"));
	QFile::remove(filePathTmp);

	return rootObj;
}


QJsonObject CObjectCollectionControllerCompBase::ExportObject(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const
{
	if (!m_objectCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'ObjectCollection' was not set", "CObjectCollectionControllerCompBase");
		return QJsonObject();
	}

	const imtgql::CGqlParamObject* inputParamPtr = gqlRequest.GetParamObject("input");
	if (inputParamPtr == nullptr){
		errorMessage = QT_TR_NOOP("Unable to import the object. GQL input params is invalid.");
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");
		return QJsonObject();
	}

	QByteArray objectId = inputParamPtr->GetParamArgumentValue("id").toByteArray();
	QString mimeType = inputParamPtr->GetParamArgumentValue("mimeType").toString();

	if (!CheckObjectAccess(gqlRequest, {objectId}, imtauth::IDocumentShareInfo::DAL_VIEW, errorMessage)){
		return QJsonObject();
	}

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!m_objectCollectionCompPtr->GetObjectData(objectId, dataPtr)){
		errorMessage = QStringLiteral("Unable to export the object with ID: '%1'. Error: Object does not exists").arg(objectId);
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");

		return QJsonObject();
	}

	int index = GetMimeTypeIndex(mimeType);
	if (index < 0){
		errorMessage = "Mime type is invalid";
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");

		return QJsonObject();
	}
	if (index >= m_importExportObjectFactCompPtr.GetCount()){
		errorMessage = "Import/Export object factory index out of range";
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");

		return QJsonObject();
	}
	if (index >= m_filePersistenceCompPtr.GetCount()){
		errorMessage = "File persistence index out of range";
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");

		return QJsonObject();
	}

	imtbase::CMimeType mime;
	if (!mime.FromString(mimeType)){
		errorMessage = QStringLiteral("Unable to parse mime type");
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");

		return QJsonObject();
	}

	QString extension = GetExtensionFromMimeType(mime);
	QString objectName = GetExportFileName(objectId);

	QTemporaryDir tempDir;
	QString fileName = objectName + "." + extension;
	QString filePathTmp = tempDir.path() + "/" + fileName;

	istd::IChangeableUniquePtr objectPersistenceInstancePtr = m_importExportObjectFactCompPtr.CreateInstance(index);
	if (!objectPersistenceInstancePtr.IsValid()){
		errorMessage = QStringLiteral("Unable to import object to the collection. Error: Object persistence instance is invalid");
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");

		return QJsonObject();
	}

	if (!ConvertObject(*dataPtr.GetPtr(), *objectPersistenceInstancePtr.GetPtr(), errorMessage)){
		if (errorMessage.isEmpty()){
			errorMessage = QStringLiteral("Unable to export the object with ID: '%1'. Error: Object conversion failed").arg(objectId);
		}
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");

		return QJsonObject();
	}

	if (m_filePersistenceCompPtr[index]->SaveToFile(*objectPersistenceInstancePtr.GetPtr(), filePathTmp) != ifile::IFilePersistence::OS_OK){
		errorMessage = QStringLiteral("Unable to export the object with ID: '%1'. Error: Saving data to the file '%1' failed").arg(objectId, filePathTmp);
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");

		return QJsonObject();
	}

	QFile file(filePathTmp);
	if (!file.open(QIODevice::ReadOnly)){
		errorMessage = QStringLiteral("Unable to export the object with ID: '%1'. Error: Unable to open file with name '%1'").arg(objectId, filePathTmp);
		SendErrorMessage(0, errorMessage, "CObjectCollectionControllerCompBase");
		QFile::remove(filePathTmp);

		return QJsonObject();
	}

	QByteArray data = file.readAll();
	file.close();
	QFile::remove(filePathTmp);

	QJsonObject rootObj;
	rootObj.insert(QStringLiteral("fileData"), QString::fromUtf8(data.toBase64()));
	rootObj.insert(QStringLiteral("fileName"), fileName);

	return rootObj;
}


bool CObjectCollectionControllerCompBase::ConvertObject(const istd::IChangeable& source, istd::IChangeable& target, QString& errorMessage) const
{
	Q_UNUSED(errorMessage);
	return target.CopyFrom(source);
}


bool CObjectCollectionControllerCompBase::PrepareImportedObject(const imtgql::CGqlRequest& /*gqlRequest*/, istd::IChangeable& /*object*/, QString& /*errorMessage*/) const
{
	return true;
}


int CObjectCollectionControllerCompBase::GetObjectTypeIdIndex(const QByteArray& typeId) const
{
	for (int i = 0; i < m_objectTypeIdAttrPtr.GetCount(); i++){
		if (m_objectTypeIdAttrPtr[i] == typeId){
			return i;
		}
	}

	return -1;
}


int CObjectCollectionControllerCompBase::GetMimeTypeIndex(const QString& mimeType) const
{
	for (int i = 0; i < m_mimeTypeAttrPtr.GetCount(); i++){
		if (m_mimeTypeAttrPtr[i] == mimeType){
			return i;
		}
	}

	return -1;
}


QString CObjectCollectionControllerCompBase::GetExtensionFromMimeType(const imtbase::CMimeType& mimeType) const
{
	const QString& suffix = mimeType.GetSuffix();

	if (!suffix.isEmpty()){
		return suffix;
	}

	return mimeType.GetSubType();
}


QString CObjectCollectionControllerCompBase::GetExportFileName(const QByteArray& objectId) const
{
	QString objectName = m_objectCollectionCompPtr->GetElementInfo(objectId, imtbase::ICollectionInfo::EIT_NAME).toString();
	if (objectName.isEmpty()){
		objectName = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	}

	return objectName;
}


bool CObjectCollectionControllerCompBase::UpdateObjectFromRequest(
			const imtgql::CGqlRequest& /*gqlRequest*/,
			istd::IChangeable& /*object*/,
			QString& /*errorMessage*/) const
{
	return false;
}


QVariant CObjectCollectionControllerCompBase::GetInputArgumentFromRequest(
			const imtgql::CGqlRequest& gqlRequest,
			const QString& argumentKey) const
{
	const imtgql::CGqlParamObject* inputParamObjectPtr = gqlRequest.GetParamObject("input");
	if (inputParamObjectPtr == nullptr){
		return QVariant();
	}

	return inputParamObjectPtr->GetParamArgumentValue(argumentKey.toUtf8());
}


imtbase::ICollectionInfo::Ids CObjectCollectionControllerCompBase::ExtractObjectIdsForRemoval(
			const imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	imtbase::ICollectionInfo::Ids retVal;

	const imtgql::CGqlParamObject* inputParamPtr = gqlRequest.GetParamObject("input");
	if (inputParamPtr == nullptr){
		errorMessage = QStringLiteral("Failed to delete objects: 'input' parameter is missing or invalid.");
		SendErrorMessage(0, errorMessage, "Object collection controller");
		return retVal;
	}

	sdl::V1_0::imtbase::CRemoveElementsInput removeElementsInput;
	if (!removeElementsInput.ReadFromGraphQlObject(*inputParamPtr)){
		errorMessage = QStringLiteral("Failed to delete objects: unable to parse 'input' parameters.");
		SendErrorMessage(0, errorMessage, "Object collection controller");
		return retVal;
	}

	if (removeElementsInput.elementIds.has_value()){
		retVal = removeElementsInput.elementIds->ToList();
	}
	else{
		errorMessage = QStringLiteral("Failed to delete objects: 'elementIds' list is empty.");
		SendErrorMessage(0, errorMessage, "Object collection controller");
	}

	return retVal;
}


CObjectCollectionControllerCompBase::GqlItemSetupContext CObjectCollectionControllerCompBase::CreateGqlItemSetupContext(
			const imtgql::CGqlRequest& /*gqlRequest*/,
			QString& /*errorMessage*/) const
{
	return {};
}


bool CObjectCollectionControllerCompBase::SetupGqlItemWithContext(
			const imtgql::CGqlRequest& gqlRequest,
			const GqlItemSetupContext& /*setupContext*/,
			QJsonObject& itemObj,
			const imtbase::IObjectCollectionIterator* objectCollectionIterator,
			QString& errorMessage) const
{
	return SetupGqlItem(gqlRequest, itemObj, objectCollectionIterator, errorMessage);
}


bool CObjectCollectionControllerCompBase::SetupGqlItem(
			const imtgql::CGqlRequest& gqlRequest,
			QJsonObject& itemObj,
			const QByteArray& collectionId,
			QString& /*errorMessage*/) const
{
	QByteArrayList informationIds = GetInformationIds(gqlRequest, "items");
	if (informationIds.isEmpty()){
		return false;
	}

	bool retVal = true;

	for (const QByteArray& informationId : informationIds){
		QVariant elementInformation;

		if(informationId == QByteArrayLiteral("id")){
			elementInformation = QString(collectionId);
		}
		else if(informationId == QByteArrayLiteral("name")){
			elementInformation = m_objectCollectionCompPtr->GetElementInfo(collectionId, imtbase::ICollectionInfo::EIT_NAME);
		}
		else if(informationId == QByteArrayLiteral("description")){
			elementInformation = m_objectCollectionCompPtr->GetElementInfo(collectionId, imtbase::ICollectionInfo::EIT_DESCRIPTION);
		}
		else{
			idoc::MetaInfoPtr elementMetaInfo = m_objectCollectionCompPtr->GetElementMetaInfo(collectionId);
			if (elementMetaInfo.IsValid()){
				if (informationId == QByteArrayLiteral("added")){
					elementInformation = imtcol::CCollectionRepresentationConverter::ToIsoUtcText(
							imtcol::CCollectionRepresentationConverter::FromStoredTime(elementMetaInfo->GetMetaInfo(imtbase::IObjectCollection::MIT_INSERTION_TIME).toDateTime()));
				}
				else if (informationId == QByteArrayLiteral("lastModified")){
					elementInformation = imtcol::CCollectionRepresentationConverter::ToIsoUtcText(
							imtcol::CCollectionRepresentationConverter::FromStoredTime(elementMetaInfo->GetMetaInfo(imtbase::IObjectCollection::MIT_LAST_OPERATION_TIME).toDateTime()));
				}
			}
		}

		if(elementInformation.isNull()){
			elementInformation = GetObjectInformation(informationId, collectionId);
		}

		if (elementInformation.isNull()){
			elementInformation = "";
		}

		itemObj.insert(QString::fromUtf8(informationId), QJsonValue::fromVariant(elementInformation));
	}

	return retVal;
}


bool CObjectCollectionControllerCompBase::SetupGqlItem(
			const imtgql::CGqlRequest& gqlRequest,
			QJsonObject& itemObj,
			const imtbase::IObjectCollectionIterator* objectCollectionIterator,
			QString&/*errorMessage*/) const
{
	if (objectCollectionIterator == nullptr){
		return false;
	}

	QByteArrayList informationIds = GetInformationIds(gqlRequest, "items");
	if (informationIds.isEmpty()){
		return false;
	}

	bool retVal = true;

	QByteArray collectionId = objectCollectionIterator->GetObjectId();

	idoc::MetaInfoPtr elementMetaInfo = objectCollectionIterator->GetDataMetaInfo();

	for (const QByteArray& informationId : informationIds){
		QVariant elementInformation;

		if(informationId == QByteArrayLiteral("id")){
			elementInformation = QString(collectionId);
		}
		else if(informationId == QByteArrayLiteral("name")){
			elementInformation = objectCollectionIterator->GetElementInfo("Name");
		}
		else if(informationId == QByteArrayLiteral("description")){
			elementInformation = objectCollectionIterator->GetElementInfo("Description");
		}
		else{
			if (elementMetaInfo.IsValid()){
				if (informationId == QByteArrayLiteral("added")){
					elementInformation = imtcol::CCollectionRepresentationConverter::ToIsoUtcText(
							imtcol::CCollectionRepresentationConverter::FromStoredTime(elementMetaInfo->GetMetaInfo(imtbase::IObjectCollection::MIT_INSERTION_TIME).toDateTime()));
				}
				else if (informationId == QByteArrayLiteral("lastModified")){
					elementInformation = imtcol::CCollectionRepresentationConverter::ToIsoUtcText(
							imtcol::CCollectionRepresentationConverter::FromStoredTime(elementMetaInfo->GetMetaInfo(imtbase::IObjectCollection::MIT_LAST_OPERATION_TIME).toDateTime()));
				}
			}
		}

		if(elementInformation.isNull()){
			elementInformation = GetObjectInformation(informationId, collectionId);
		}
		if (elementInformation.isNull()){
			elementInformation = "";
		}

		itemObj.insert(QString::fromUtf8(informationId), QJsonValue::fromVariant(elementInformation));
	}

	return retVal;
}


QByteArrayList CObjectCollectionControllerCompBase::GetInformationIds(const imtgql::CGqlRequest& gqlRequest, const QByteArray& objectId) const
{
	QByteArrayList retVal;
	const imtgql::CGqlFieldObject& fields = gqlRequest.GetFields();
	const imtgql::CGqlFieldObject* findObject = fields.GetFieldArgumentObjectPtr(objectId);
	if (findObject != nullptr){
		retVal =findObject->GetFieldIds();
	}

	return retVal;
}


QVariant CObjectCollectionControllerCompBase::GetObjectInformation(const QByteArray& /*informationId*/, const QByteArray& /*objectId*/) const
{
	return QVariant();
}


QByteArray CObjectCollectionControllerCompBase::GetObjectTypeIdFromRequest(const imtgql::CGqlRequest& gqlRequest) const
{
	const imtgql::CGqlParamObject* gqlInputParamPtr = gqlRequest.GetParamObject("input");
	if (gqlInputParamPtr != nullptr){
		QVariant typeId = gqlInputParamPtr->GetParamArgumentValue("typeId");
		if (!typeId.isNull()){
			return typeId.toByteArray();
		}
	}

	return QByteArray();
}


bool CObjectCollectionControllerCompBase::CreateRepresentationFromObject(
			const istd::IChangeable& /*data*/,
			const QByteArray& /*objectTypeId*/,
			const imtgql::CGqlRequest& /*gqlRequest*/,
			QJsonObject& /*dataObj*/,
			QString& /*errorMessage*/) const
{
	return false;
}


istd::IChangeableUniquePtr CObjectCollectionControllerCompBase::CreateObjectFromInputParams(
			const QList<imtgql::CGqlParamObject>& /*inputParams*/,
			QByteArray& /*objectId*/,
			QString& /*errorMessage*/) const
{
	return nullptr;
}


istd::IChangeableUniquePtr CObjectCollectionControllerCompBase::CreateObjectFromRequest(
			const imtgql::CGqlRequest& gqlRequest,
			QByteArray& newObjectId,
			QString& errorMessage) const
{
	QList<imtgql::CGqlParamObject> inputParams;
	inputParams.append(gqlRequest.GetParams());

	return CreateObjectFromInputParams(inputParams, newObjectId, errorMessage);
}


void CObjectCollectionControllerCompBase::AddAccessFilters(
			const imtgql::CGqlRequest& gqlRequest,
			const imtgql::CGqlParamObject& viewParamsGql,
			iprm::CParamsSet& filterParams) const
{
	this->SetAdditionalFilters(gqlRequest, viewParamsGql, &filterParams);

	// Inject optional tenant filter
	imtauth::CTenantFilterParam* tenantFilterPtr = CreateTenantFilterParam(gqlRequest);
	if (tenantFilterPtr != nullptr){
		// A collection whose documents can be transferred may hold system documents, which the lists of all documents show
		if (m_documentShareManagerCompPtr.IsValid() || m_documentTenantTransferCompPtr.IsValid()){
			tenantFilterPtr->SetSharingScope(SharingScopeFromString(QString::fromUtf8(gqlRequest.GetHeader(s_sharingScopeHeaderId))));
		}

		filterParams.SetEditableParameter("TenantFilter", tenantFilterPtr, true);
	}

	// The documents by the contracts they are shared under, told by a header as the sharing scope is
	if (m_documentShareManagerCompPtr.IsValid()){
		imtauth::IContractDocumentFilterUniquePtr contractFilterPtr = CreateContractDocumentFilter(gqlRequest.GetHeader(s_contractFilterHeaderId));
		if (contractFilterPtr.IsValid()){
			filterParams.SetEditableParameter("ContractFilter", contractFilterPtr.PopInterfacePtr(), true);
		}
	}
}


void CObjectCollectionControllerCompBase::PrepareFilters(
			const imtgql::CGqlRequest& gqlRequest,
			const imtgql::CGqlParamObject& inputParamsGql,
			iprm::CParamsSet& filterParams) const
{
	AddAccessFilters(gqlRequest, inputParamsGql, filterParams);

	const imtgql::CGqlParamObject* complexFilterModelPtr = inputParamsGql.GetParamArgumentObjectPtr("filterModel");
	const imtgql::CGqlParamObject* documentFilterModelPtr = inputParamsGql.GetParamArgumentObjectPtr("documentFilterModel");

	sdl::V1_0::imtbase::CParamsSet paramsSet;
	if (inputParamsGql.ContainsParam("parameters") && paramsSet.ReadFromGraphQlObject(inputParamsGql)){
		for (sdl::V1_0::imtbase::CParameter parameter: paramsSet.parameters->ToList()){
			if (parameter.id){
				QByteArray parameterId = *parameter.id;
				const iser::ISerializable* parameterPtr = m_selectionParams.GetParameter(parameterId);
				if (parameterPtr != nullptr){
					iser::ISerializableUniquePtr filterParameterPtr;
					filterParameterPtr.MoveCastedPtr(parameterPtr->CloneMe());
					if (filterParameterPtr.IsValid()){
						if (parameterId == m_complexCollectionFilterRepresentationController.GetTypeId()){
							imtbase::CComplexCollectionFilter* complexFilterPtr = dynamic_cast<imtbase::CComplexCollectionFilter*>(filterParameterPtr.GetPtr());
							if (complexFilterPtr != nullptr){
								ReplaceComplexFilterFields(*complexFilterPtr);
								SetAdditionalFilters(gqlRequest, *complexFilterPtr);
							}
						}

						filterParams.SetEditableParameter(parameterId, filterParameterPtr);
					}
				}
			}
		}
		if (!GetParamsSetFromRepresentation(paramsSet, filterParams)){
			SendErrorMessage(0, QStringLiteral("Unable to read filter params set for collection '%1'. Error: Selection Params parsing failed").arg(*m_collectionIdAttrPtr));
		}
	}

	if (complexFilterModelPtr != nullptr){
		sdl::V1_0::imtbase::CComplexCollectionFilter complexFilterSdl;
		bool isComplexFilterOk = complexFilterSdl.ReadFromGraphQlObject(*complexFilterModelPtr);
		if (isComplexFilterOk){
			istd::TDelPtr<imtbase::CComplexCollectionFilter> complexFilterPtr = new imtbase::CComplexCollectionFilter();
			if (m_complexCollectionFilterRepresentationController.GetDataModelFromSdlRepresentation(*complexFilterPtr, complexFilterSdl)){
				ReplaceComplexFilterFields(*complexFilterPtr);
				SetAdditionalFilters(gqlRequest, *complexFilterPtr);

				if (!MergeIntoAccessFilter(filterParams, *complexFilterPtr)){
					filterParams.SetEditableParameter("ComplexFilter", complexFilterPtr.PopPtr(), true);
				}
			}
			else{
				SendErrorMessage(0, QStringLiteral("Unable to create collection filter from SDL representation"));
			}
		}
		else{
			SendErrorMessage(0, QStringLiteral("Unable to read SDL filter model from GraphQL object"));
		}
	}

	if (documentFilterModelPtr != nullptr){
		sdl::V1_0::imtbase::CDocumentCollectionFilter documentFilterSdl;
		bool isDocumentFilterOk = documentFilterSdl.ReadFromGraphQlObject(*documentFilterModelPtr);
		if (isDocumentFilterOk){
			istd::TDelPtr<imtcol::CDocumentCollectionFilter> documentFilterPtr = new imtcol::CDocumentCollectionFilter();
			if (imtcol::CDocumentCollectionFilterRepresentationController::DocumentCollectionFilterRepresentationToModel(documentFilterSdl, *documentFilterPtr, GetLogPtr())){
				filterParams.SetEditableParameter("DocumentFilter", documentFilterPtr.PopPtr(), true);
			}
		}
	}

	// The contracts the documents are shared under, as the organization of the request sees them
	const imtgql::CGqlParamObject* contractFilterModelPtr = inputParamsGql.GetParamArgumentObjectPtr("contractFilterModel");
	if (contractFilterModelPtr != nullptr && m_documentShareManagerCompPtr.IsValid()){
		sdl::V1_0::imtbase::CContractDocumentFilter contractFilterSdl;
		if (contractFilterSdl.ReadFromGraphQlObject(*contractFilterModelPtr)){
			imtauth::IContractDocumentFilterUniquePtr contractFilterPtr = CreateContractDocumentFilter(
						contractFilterSdl.mode.value_or(QString()),
						contractFilterSdl.contractIds ? contractFilterSdl.contractIds->ToList() : QByteArrayList());
			if (contractFilterPtr.IsValid()){
				filterParams.SetEditableParameter("ContractFilter", contractFilterPtr.PopInterfacePtr(), true);
			}
		}
		else{
			SendErrorMessage(0, QStringLiteral("Unable to read the contract filter from GraphQL object"));
		}
	}

	ApplyHeaderFilters(gqlRequest, filterParams);
}


void CObjectCollectionControllerCompBase::SetSearchHeaders(imtgql::CGqlRequest& gqlRequest) const
{
	const int count = qMin(m_headerFilterHeaderIdsAttrPtr.GetCount(), m_searchHeaderValuesAttrPtr.GetCount());
	for (int i = 0; i < count; ++i){
		// The headers of a request are kept in lower case
		gqlRequest.SetHeader(QByteArray(m_headerFilterHeaderIdsAttrPtr[i]).toLower(), m_searchHeaderValuesAttrPtr[i]);
	}
}


void CObjectCollectionControllerCompBase::ApplyHeaderFilters(const imtgql::CGqlRequest& gqlRequest, iprm::CParamsSet& filterParams) const
{
	imtbase::IComplexCollectionFilter::FilterExpression fixedExpression;
	fixedExpression.logicalOperation = imtbase::IComplexCollectionFilter::LO_AND;

	const int count = qMin(m_headerFilterHeaderIdsAttrPtr.GetCount(), m_headerFilterFieldIdsAttrPtr.GetCount());
	for (int i = 0; i < count; ++i){
		const QByteArray headerValue = gqlRequest.GetHeader(m_headerFilterHeaderIdsAttrPtr[i]);
		if (!headerValue.isEmpty()){
			fixedExpression.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter(m_headerFilterFieldIdsAttrPtr[i], QString::fromUtf8(headerValue));
		}
	}

	AddFixedFilters(gqlRequest, fixedExpression);

	if (fixedExpression.fieldFilters.isEmpty() && fixedExpression.filterExpressions.isEmpty()){
		return;
	}

	imtbase::CComplexCollectionFilter* complexFilterPtr = dynamic_cast<imtbase::CComplexCollectionFilter*>(filterParams.GetEditableParameter(QByteArrayLiteral("ComplexFilter")));
	if (complexFilterPtr == nullptr){
		istd::TDelPtr<imtbase::CComplexCollectionFilter> newFilterPtr = new imtbase::CComplexCollectionFilter();
		newFilterPtr->SetFilterExpression(fixedExpression);

		filterParams.SetEditableParameter(QByteArrayLiteral("ComplexFilter"), newFilterPtr.PopPtr(), true);

		return;
	}

	// The client's own filter becomes a nested expression, so its OR-logic cannot widen the fixed restriction.
	const imtbase::IComplexCollectionFilter::FilterExpression& clientExpression = complexFilterPtr->GetFilterExpression();
	if (!clientExpression.fieldFilters.isEmpty() || !clientExpression.filterExpressions.isEmpty()){
		fixedExpression.filterExpressions << clientExpression;
	}

	complexFilterPtr->SetFilterExpression(fixedExpression);
}


void CObjectCollectionControllerCompBase::AddFixedFilters(
			const imtgql::CGqlRequest& /*gqlRequest*/,
			imtbase::IComplexCollectionFilter::FilterExpression& /*fixedExpression*/) const
{
}


void CObjectCollectionControllerCompBase::SetAdditionalFilters(
			const imtgql::CGqlRequest& /*gqlRequest*/,
			const imtgql::CGqlParamObject& /*viewParamsGql*/,
			iprm::CParamsSet* /*filterParamsPtr*/) const
{
}


void CObjectCollectionControllerCompBase::SetAdditionalFilters(
			const imtgql::CGqlRequest& /*gqlRequest*/,
			imtbase::CComplexCollectionFilter& /*complexFilter*/) const
{
}


imtauth::CTenantFilterParam* CObjectCollectionControllerCompBase::CreateTenantFilterParam(
			const imtgql::CGqlRequest& gqlRequest) const
{
	bool filterEnabled = m_tenantFilterEnabledAttrPtr.IsValid() ? *m_tenantFilterEnabledAttrPtr : false;
	if (!filterEnabled){
		return nullptr;
	}

	imtauth::CTenantFilterParam* tenantFilterPtr = imtauthgql::CreateTenantFilterParam(gqlRequest);
	if (tenantFilterPtr != nullptr && m_documentShareManagerCompPtr.IsValid()){
		SetEffectiveShares(*tenantFilterPtr, m_documentShareManagerCompPtr.GetPtr());
	}

	return tenantFilterPtr;
}


QString CObjectCollectionControllerCompBase::GetObjectNameFromRequest(const imtgql::CGqlRequest& gqlRequest) const
{
	const imtgql::CGqlParamObject* gqlInputParamPtr = gqlRequest.GetParamObject("input");
	if (gqlInputParamPtr == nullptr){
		SendErrorMessage(0, "'input' parameter not found", "CObjectCollectionControllerCompBase::GetObjectNameFromRequest");

		return QString();
	}
	QString name = gqlInputParamPtr->GetParamArgumentValue("name").toString();

	return name;
}


bool CObjectCollectionControllerCompBase::CreateCollectionFilterFromViewParamsSdl(
			const sdl::V1_0::imtbase::CCollectionViewParams& viewParams,
			int& offset,
			int& count,
			iprm::CParamsSet& filterParams) const
{
	offset = 0;
	if (viewParams.offset){
		offset = *viewParams.offset;
	}

	count = -1;
	if (viewParams.count){
		count = *viewParams.count;
	}

	if (viewParams.filterModel){
		sdl::V1_0::imtbase::CComplexCollectionFilter sdlFilter = *viewParams.filterModel;
		if (!CreateCollectionFilterFromSdl(sdlFilter, filterParams)){
			return false;
		}
	}

	if (viewParams.documentFilterModel){
		sdl::V1_0::imtbase::CDocumentCollectionFilter documentFilterModel = *viewParams.documentFilterModel;
		if (!CreateDocumentFilterFromSdl(documentFilterModel, filterParams)){
			return false;
		}
	}

	return true;
}


bool CObjectCollectionControllerCompBase::CreateCollectionFilterFromSdl(
			sdl::V1_0::imtbase::CComplexCollectionFilter& collectionFilter,
			iprm::CParamsSet& filterParams) const
{
	istd::TDelPtr<imtbase::CComplexCollectionFilter> complexFilterPtr = new imtbase::CComplexCollectionFilter();
	if (m_complexCollectionFilterRepresentationController.GetDataModelFromSdlRepresentation(*complexFilterPtr, collectionFilter)){
		ReplaceComplexFilterFields(*complexFilterPtr);
		filterParams.SetEditableParameter("ComplexFilter", complexFilterPtr.PopPtr(), true);

		return true;
	}

	return false;
}


bool CObjectCollectionControllerCompBase::CreateDocumentFilterFromSdl(
			sdl::V1_0::imtbase::CDocumentCollectionFilter& documentFilter,
			iprm::CParamsSet& filterParams) const
{
	istd::TDelPtr<imtcol::CDocumentCollectionFilter> documentFilterPtr = new imtcol::CDocumentCollectionFilter();
	if (imtcol::CDocumentCollectionFilterRepresentationController::DocumentCollectionFilterRepresentationToModel(
					documentFilter,
					*documentFilterPtr,
					GetLogPtr())){
		filterParams.SetEditableParameter("DocumentFilter", documentFilterPtr.PopPtr(), true);

		return true;
	}

	return  false;
}


QString CObjectCollectionControllerCompBase::ConvertMetaInfoToString(int /*infoType*/, const QVariant& metaInfoValue) const
{
	return metaInfoValue.toString();
}


istd::IChangeableUniquePtr CObjectCollectionControllerCompBase::CreateObject(const QByteArray& typeId) const
{
	int index = GetObjectTypeIdIndex(typeId);
	if (m_objectFactCompPtr.IsValid() && index < m_objectFactCompPtr.GetCount()){
		return m_objectFactCompPtr.CreateInstance(index);
	}

	return nullptr;
}


bool CObjectCollectionControllerCompBase::DoUpdateObjectFromRequest(
			const imtgql::CGqlRequest& gqlRequest,
			istd::IChangeable& object,
			QByteArray& objectId,
			QString& errorMessage) const
{
	if(UpdateObjectFromRequest(gqlRequest, object, errorMessage)){
		return true;
	}

	const imtgql::CGqlParamObject* inputParamPtr = gqlRequest.GetParamObject("input");
	if (inputParamPtr == nullptr){
		errorMessage = QStringLiteral("Unable to update an object. GraphQL input params is invalid.");
		SendErrorMessage(0, errorMessage, "Object collection controller");

		return false;
	}

	QString createErrorMessage;
	istd::IChangeableUniquePtr savedObjectPtr = CreateObjectFromRequest(gqlRequest, objectId, createErrorMessage);
	if (!savedObjectPtr.IsValid()){
		if (errorMessage.isEmpty()){
			errorMessage = QStringLiteral("Can not create object for update: '%1'").arg(objectId);
		}

		SendErrorMessage(0, errorMessage, "Object collection controller");

		return false;
	}


	return object.CopyFrom(*savedObjectPtr);
}


bool CObjectCollectionControllerCompBase::GetParamsSetFromRepresentation(sdl::V1_0::imtbase::CParamsSet& representation, iprm::CParamsSet& paramsSet) const
{
	// The representation is read only into the parameters that the set already has.
	if (representation.parameters){
		const imtsdl::TElementList<sdl::V1_0::imtbase::CParameter> parameters = *representation.parameters;
		for (const istd::TNullableValue<sdl::V1_0::imtbase::CParameter>& parameter : parameters){
			if (!parameter->id || paramsSet.GetParameter(*parameter->id) != nullptr){
				continue;
			}

			const iser::ISerializable* registeredFilterPtr = m_selectionParams.GetParameter(*parameter->id);
			if (registeredFilterPtr == nullptr){
				continue;
			}

			iser::ISerializableUniquePtr filterPtr;
			if (filterPtr.MoveCastedPtr(registeredFilterPtr->CloneMe())){
				paramsSet.SetEditableParameter(*parameter->id, filterPtr);
			}
		}
	}

	QJsonObject jsonObject;
	if (!representation.WriteToJsonObject(jsonObject)){
		return false;
	}

	if (!m_paramSetRepresentationController.GetDataModelFromRepresentation(jsonObject, paramsSet)){
		return false;
	}

	if (paramsSet.GetParamIds().contains("ComplexFilter")){
		imtbase::IComplexCollectionFilter* complexFilterParamPtr = dynamic_cast<imtbase::IComplexCollectionFilter*>(paramsSet.GetEditableParameter("ComplexFilter"));
		if (complexFilterParamPtr != nullptr){
			ReplaceComplexFilterFields(*complexFilterParamPtr);
		}
	}

	return true;
}


bool CObjectCollectionControllerCompBase::RegisterFilterToSelectionParams(
			iser::ISerializable& filterParam,
			const imtserverapp::IJsonRepresentationController& representationController)
{
	imtserverapp::IJsonRepresentationController::RepresentationInfo info = representationController.GetRepresentationInfo();
	if (!m_selectionParams.SetEditableParameter(info.modelId, &filterParam)){
		return false;
	}

	return m_paramSetRepresentationController.RegisterSubController(representationController);
}


bool CObjectCollectionControllerCompBase::OnBeforeRemoveElements(
			const QByteArrayList& /*elementIds*/,
			const imtgql::CGqlRequest& /*gqlRequest*/,
			QString& /*errorMessage*/) const
{
	return true;
}


void CObjectCollectionControllerCompBase::OnAfterRemoveElements(
			const QByteArrayList& /*elementIds*/,
			const imtgql::CGqlRequest& /*gqlRequest*/) const
{
}


bool CObjectCollectionControllerCompBase::OnBeforeSetObjectName(
			const QByteArray& /*objectId*/,
			QString& /*newName*/,
			const imtgql::CGqlRequest& /*gqlRequest*/,
			QString& /*errorMessage*/) const
{
	return true;
}


void CObjectCollectionControllerCompBase::OnAfterSetObjectName(
			const QByteArray& /*objectId*/,
			const QString& /* oldName */,
			const QString& /*newName*/,
			const imtgql::CGqlRequest& /*gqlRequest*/) const
{
}


bool CObjectCollectionControllerCompBase::OnBeforeSetObjectDescription(
			const QByteArray& /*objectId*/,
			QString& /*description*/,
			const imtgql::CGqlRequest& /*gqlRequest*/,
			QString& /*errorMessage*/) const
{
	return true;
}


void CObjectCollectionControllerCompBase::OnAfterSetObjectDescription(
			const QByteArray& /*objectId*/,
			const QString& /*description*/,
			const imtgql::CGqlRequest& /*gqlRequest*/) const
{
}


bool CObjectCollectionControllerCompBase::IsDescriptionStoredInDocument() const
{
	return false;
}


bool CObjectCollectionControllerCompBase::IsChangeRecorded(imtbase::IOperationContext* operationContextPtr, const QByteArray& key) const
{
	const imtbase::IObjectCollection* changesPtr = operationContextPtr != nullptr ? operationContextPtr->GetChangesCollection() : nullptr;
	if (changesPtr == nullptr){
		return false;
	}

	const imtbase::ICollectionInfo::Ids changeIds = changesPtr->GetElementIds();
	for (const QByteArray& changeId : changeIds){
		imtbase::IObjectCollection::DataPtr dataPtr;
		if (changesPtr->GetObjectData(changeId, dataPtr)){
			const auto* descriptionPtr = dynamic_cast<const imtbase::IOperationDescription*>(dataPtr.GetPtr());
			if (descriptionPtr != nullptr && descriptionPtr->GetKey() == key){
				return true;
			}
		}
	}

	return false;
}


istd::IChangeableUniquePtr CObjectCollectionControllerCompBase::CreateAdaptedObjectData(
			const QByteArray& /*objectId*/,
			const istd::IChangeable& /*object*/,
			const imtgql::CGqlRequest& /*gqlRequest*/,
			QString& /*errorMessage*/) const
{
	return istd::IChangeableUniquePtr();
}


bool CObjectCollectionControllerCompBase::CreateElementAttributeHistoryEntry(
			const QByteArray& objectId,
			const QByteArray& operationTypeId,
			const QByteArray& key,
			const QString& keyName,
			const QString& oldValue,
			const QString& newValue) const
{
	if (!m_operationContextControllerCompPtr.IsValid() || !m_objectCollectionCompPtr.IsValid()){
		return false;
	}

	if (oldValue == newValue){
		return false;
	}

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!m_objectCollectionCompPtr->GetObjectData(objectId, dataPtr) || !dataPtr.IsValid()){
		SendWarningMessage(
			0,
			QStringLiteral("Unable to write history entry for object '%1'. Error: Object data is not available").arg(objectId),
			"CObjectCollectionControllerCompBase");

		return false;
	}

	iprm::CParamsSet changeParams;

	iprm::CTextParam keyParam;
	keyParam.SetText(QString::fromUtf8(key));
	changeParams.SetEditableParameter("Key", &keyParam);

	iprm::CTextParam keyNameParam;
	keyNameParam.SetText(keyName);
	changeParams.SetEditableParameter("KeyName", &keyNameParam);

	iprm::CTextParam oldValueParam;
	oldValueParam.SetText(oldValue);
	changeParams.SetEditableParameter("OldValue", &oldValueParam);

	iprm::CTextParam newValueParam;
	newValueParam.SetText(newValue);
	changeParams.SetEditableParameter("NewValue", &newValueParam);

	istd::TDelPtr<imtbase::IOperationContext> operationContextPtr = m_operationContextControllerCompPtr->CreateOperationContext(
				operationTypeId, objectId, dataPtr.GetPtr(), &changeParams);
	if (!operationContextPtr.IsValid()){
		return false;
	}

	// Storing the unchanged document body creates the revision that carries the history entry.
	if (!m_objectCollectionCompPtr->SetObjectData(objectId, *dataPtr.GetPtr(), istd::IChangeable::CM_WITHOUT_REFS, operationContextPtr.GetPtr())){
		SendWarningMessage(
			0,
			QStringLiteral("Unable to write history entry for object '%1'. Error: Storing the document revision failed").arg(objectId),
			"CObjectCollectionControllerCompBase");

		return false;
	}

	return true;
}


QByteArray CObjectCollectionControllerCompBase::ExtractObjectIdFromGetObjectTypeIdGqlRequest(const imtgql::CGqlRequest& gqlRequest) const
{
	sdl::V1_0::imtbase::CGetObjectTypeIdGqlRequest getObjectTypeIdGqlRequest(gqlRequest, false);
	if (getObjectTypeIdGqlRequest.IsValid()){
		auto arguments = getObjectTypeIdGqlRequest.GetRequestedArguments();
		if (arguments.input->objectId.HasValue()){
			return *arguments.input->objectId;
		}
	}

	return QByteArray();
}


QByteArray CObjectCollectionControllerCompBase::ExtractObjectIdFromGetObjectDataGqlRequest(const imtgql::CGqlRequest& gqlRequest) const
{
	sdl::V1_0::imtbase::CGetObjectDataGqlRequest getObjectDataGqlRequest(gqlRequest, false);
	if (getObjectDataGqlRequest.IsValid()){
		auto arguments = getObjectDataGqlRequest.GetRequestedArguments();
		if (arguments.input->objectId.HasValue()){
			return *arguments.input->objectId;
		}
	}

	return QByteArray();
}

bool CObjectCollectionControllerCompBase::SerializeObject(
			istd::IChangeable& object,
			QByteArray& objectData) const
{
	objectData.clear();

	iser::ISerializable* serializableObject = dynamic_cast<iser::ISerializable*>(&object);
	if (serializableObject == nullptr){
		return false;
	}

	istd::TDelPtr<iser::CJsonMemWriteArchive> archivePtr;
	if (m_versionInfoCompPtr.IsValid()){
		archivePtr.SetPtr(new iser::CJsonMemWriteArchive(m_versionInfoCompPtr.GetPtr()));
	}
	else{
		archivePtr.SetPtr(new iser::CJsonMemWriteArchive());
	}

	if (!serializableObject->Serialize(*archivePtr.GetPtr())){
		return false;
	}

	objectData = archivePtr->GetData();

	return true;
}


bool CObjectCollectionControllerCompBase::DeSerializeObject(
			istd::IChangeable& object,
			const QByteArray& objectData) const
{
	iser::ISerializable* serializableObject = dynamic_cast<iser::ISerializable*>(&object);
	if (serializableObject == nullptr){
		return false;
	}

	iser::CJsonMemReadArchive archive(objectData);
	return serializableObject->Serialize(archive);
}


void CObjectCollectionControllerCompBase::SetupSharingInfo(const imtauth::ITenantFilterParam* tenantFilterPtr, const QByteArray& objectId, QJsonObject& itemObj) const
{
	imtauth::DocumentSharingInfo sharingInfo;
	if (tenantFilterPtr != nullptr && tenantFilterPtr->GetTenantType() == imtbase::TT_ORGANIZATION && !tenantFilterPtr->GetTenantId().isEmpty()){
		sharingInfo = m_documentShareManagerCompPtr->GetDocumentSharingInfo(objectId, *tenantFilterPtr);
	}

	// The list holds the document: a document no share gives access to is an own one, or one of no organization
	const imtauth::IDocumentShareInfo::AccessLevel accessLevel = sharingInfo.accessLevel == imtauth::IDocumentShareInfo::DAL_NONE
				? imtauth::IDocumentShareInfo::DAL_OWNER
				: sharingInfo.accessLevel;

	QJsonArray contractIds;
	for (const QByteArray& contractId : sharingInfo.contractIds){
		contractIds.append(QString::fromUtf8(contractId));
	}

	itemObj.insert(QString::fromUtf8(s_sharingAccessFieldId), DocumentAccessLevelToString(accessLevel));
	itemObj.insert(QString::fromUtf8(s_sharingContractsFieldId), contractIds);
	itemObj.insert(QString::fromUtf8(s_sharingOwnerFieldId), sharingInfo.ownerTenantName);
}


void CObjectCollectionControllerCompBase::SetupSystemDocumentInfo(const imtgql::CGqlRequest& gqlRequest, const QByteArrayList& objectIds, QJsonArray& items) const
{
	if (!m_documentTenantTransferCompPtr.IsValid()){
		return;
	}

	QSet<QByteArray> systemObjectIds;
	if (!GetSystemObjectIds(objectIds, systemObjectIds)){
		SendErrorMessage(0, QStringLiteral("The spaces of the documents of collection '%1' could not be read, the list gives them for reading only").arg(*m_collectionIdAttrPtr), "CObjectCollectionControllerCompBase");

		// Each of the documents may be a system document
		for (int i = 0; i < items.size(); ++i){
			QJsonObject itemObj = items[i].toObject();
			itemObj.insert(QString::fromUtf8(s_sharingAccessFieldId), DocumentAccessLevelToString(imtauth::IDocumentShareInfo::DAL_VIEW));
			items[i] = itemObj;
		}

		return;
	}

	const QString accessLevel = systemObjectIds.isEmpty() ? QString() : DocumentAccessLevelToString(GetSystemDocumentsAccessLevel(gqlRequest));
	const QString ownerName = systemObjectIds.isEmpty() ? QString() : GetSystemSpaceName(gqlRequest);

	for (int i = 0; i < items.size() && i < objectIds.size(); ++i){
		QJsonObject itemObj = items[i].toObject();

		const bool isSystem = systemObjectIds.contains(objectIds[i]);
		itemObj.insert(QString::fromUtf8(s_systemDocumentFieldId), isSystem);
		if (isSystem){
			itemObj.insert(QString::fromUtf8(s_sharingAccessFieldId), accessLevel);
			itemObj.insert(QString::fromUtf8(s_sharingContractsFieldId), QJsonArray());
			itemObj.insert(QString::fromUtf8(s_sharingOwnerFieldId), ownerName);
		}

		items[i] = itemObj;
	}
}


bool CObjectCollectionControllerCompBase::GetSystemObjectIds(const QByteArrayList& objectIds, QSet<QByteArray>& systemObjectIds) const
{
	systemObjectIds.clear();

	if (!m_documentTenantTransferCompPtr.IsValid() || objectIds.isEmpty()){
		return true;
	}

	imtauth::IDocumentTenantTransfer::DocumentOwners owners;
	if (!m_documentTenantTransferCompPtr->GetDocumentOwners(objectIds, owners)){
		return false;
	}

	for (auto iter = owners.cbegin(); iter != owners.cend(); ++iter){
		if (iter.value().tenantType == imtbase::TT_SYSTEM){
			systemObjectIds.insert(iter.key());
		}
	}

	return true;
}


QString CObjectCollectionControllerCompBase::GetSystemSpaceName(const imtgql::CGqlRequest& gqlRequest) const
{
	return TranslateTransferText(gqlRequest, QT_TRANSLATE_NOOP("CObjectCollectionControllerCompBase", "System"));
}


imtauth::IDocumentShareInfo::AccessLevel CObjectCollectionControllerCompBase::GetSystemDocumentsAccessLevel(const imtgql::CGqlRequest& gqlRequest)
{
	if (IsAccessCheckBypassed(gqlRequest)){
		return imtauth::IDocumentShareInfo::DAL_OWNER;
	}

	const istd::TDelPtr<imtauth::CTenantFilterParam> tenantFilterPtr(imtauthgql::CreateTenantFilterParam(gqlRequest));

	return tenantFilterPtr.IsValid() ? tenantFilterPtr->GetSystemDocumentsAccessLevel() : imtauth::IDocumentShareInfo::DAL_VIEW;
}


void CObjectCollectionControllerCompBase::AppendSharingMetaInfo(
			const imtgql::CGqlRequest& gqlRequest,
			const QByteArray& objectId,
			QList<sdl::V1_0::imtbase::CParameter>& parameters) const
{
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	const QByteArray tenantId = gqlContextPtr != nullptr ? gqlContextPtr->GetTenantId() : QByteArray();

	const QByteArray languageId = gqlContextPtr != nullptr ? gqlContextPtr->GetLanguageId() : QByteArray();
	auto translate = [this, &languageId](const char* text){
		return m_translationManagerCompPtr.IsValid()
					? iqt::GetTranslation(m_translationManagerCompPtr.GetPtr(), QByteArray(text), languageId, QByteArrayLiteral("Attribute"))
					: QString::fromUtf8(text);
	};

	auto addParameter = [&parameters, &translate](const QByteArray& id, const char* name, const QByteArray& typeId, const QString& data){
		sdl::V1_0::imtbase::CParameter parameter;
		parameter.id = id;
		parameter.name = translate(name);
		parameter.typeId = typeId;
		parameter.data = data;

		parameters << parameter;
	};

	auto accessText = [&translate](imtauth::IDocumentShareInfo::AccessLevel accessLevel){
		return accessLevel == imtauth::IDocumentShareInfo::DAL_EDIT ? translate("Can edit") : translate("Can view");
	};

	QStringList targets;
	for (const imtauth::IDocumentShareInfoSharedPtr& sharePtr : m_documentShareManagerCompPtr->GetDocumentShares(objectId)){
		if (!tenantId.isEmpty() && sharePtr->GetTargetTenantId() == tenantId){
			addParameter(QByteArrayLiteral("SharedBy"), "Shared by", QByteArrayLiteral("String"), sharePtr->GetOwnerTenantName());
			addParameter(QByteArrayLiteral("SharedAccess"), "Access", QByteArrayLiteral("String"), accessText(sharePtr->GetAccessLevel()));

			const QDateTime validUntil = sharePtr->GetValidUntil();
			if (validUntil.isValid()){
				addParameter(QByteArrayLiteral("SharedUntil"), "Shared until", QByteArrayLiteral("DateTime"), validUntil.toUTC().toString(Qt::ISODate));
			}

			return;
		}

		targets << QStringLiteral("%1 (%2)").arg(sharePtr->GetTargetTenantName(), accessText(sharePtr->GetAccessLevel()));
	}

	if (!targets.isEmpty()){
		addParameter(QByteArrayLiteral("SharedWith"), "Shared with", QByteArrayLiteral("StringList"), targets.join(QStringLiteral(",")));
	}
}


QJsonObject CObjectCollectionControllerCompBase::CreateElementMetaInfoResponse(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const
{
	sdl::V1_0::imtbase::CGetElementMetaInfoGqlRequest metaInfoRequest(gqlRequest, false);
	if (!metaInfoRequest.IsValid()){
		return BaseClass::CreateInternalResponse(gqlRequest, errorMessage);
	}

	QByteArray objectId;
	sdl::V1_0::imtbase::GetElementMetaInfoRequestArguments arguments = metaInfoRequest.GetRequestedArguments();
	if (arguments.input && arguments.input->elementId){
		objectId = *arguments.input->elementId;
	}

	// Checked here as well, so that collections overriding OnGetElementMetaInfo stay isolated
	if (!CheckObjectAccess(gqlRequest, {objectId}, imtauth::IDocumentShareInfo::DAL_VIEW, errorMessage)){
		return QJsonObject();
	}

	sdl::V1_0::imtbase::CGetElementMetaInfoPayload payload = OnGetElementMetaInfo(metaInfoRequest, gqlRequest, errorMessage);
	if (!errorMessage.isEmpty()){
		return QJsonObject();
	}

	sdl::V1_0::imtbase::CElementMetaInfo elementMetaInfo;
	if (payload.elementMetaInfo){
		elementMetaInfo = *payload.elementMetaInfo;
	}

	QList<sdl::V1_0::imtbase::CParameter> parameters;
	if (elementMetaInfo.infoParams){
		parameters = elementMetaInfo.infoParams->ToList();
	}

	AppendSharingMetaInfo(gqlRequest, objectId, parameters);

	elementMetaInfo.infoParams.Emplace();
	elementMetaInfo.infoParams->FromList(parameters);
	payload.elementMetaInfo = elementMetaInfo;

	QJsonObject dataObj;
	if (!payload.WriteToJsonObject(dataObj)){
		errorMessage = QStringLiteral("Unable to create the element meta info response");

		return QJsonObject();
	}

	QJsonObject responseObj;
	responseObj.insert(QStringLiteral("data"), dataObj);

	return responseObj;
}


bool CObjectCollectionControllerCompBase::CheckObjectRead(
			const imtgql::CGqlRequest& gqlRequest,
			const QByteArray& objectId,
			QString& errorMessage) const
{
	return CheckObjectAccess(gqlRequest, {objectId}, imtauth::IDocumentShareInfo::DAL_VIEW, errorMessage);
}


bool CObjectCollectionControllerCompBase::CheckObjectChange(
			const imtgql::CGqlRequest& gqlRequest,
			const QByteArray& objectId,
			const istd::IChangeable* dataPtr,
			QString& errorMessage) const
{
	if (!CheckObjectAccess(gqlRequest, {objectId}, imtauth::IDocumentShareInfo::DAL_EDIT, errorMessage)){
		return false;
	}

	return dataPtr == nullptr || CheckObjectData(gqlRequest, objectId, *dataPtr, errorMessage);
}


bool CObjectCollectionControllerCompBase::CheckObjectData(
			const imtgql::CGqlRequest& /*gqlRequest*/,
			const QByteArray& /*objectId*/,
			const istd::IChangeable& /*object*/,
			QString& /*errorMessage*/) const
{
	return true;
}


bool CObjectCollectionControllerCompBase::AdaptObjectToStore(
			const imtgql::CGqlRequest& /*gqlRequest*/,
			const QByteArray& /*objectId*/,
			istd::IChangeable& /*object*/,
			QString& /*errorMessage*/) const
{
	return true;
}


bool CObjectCollectionControllerCompBase::CheckObjectAccess(
			const imtgql::CGqlRequest& gqlRequest,
			const QByteArrayList& objectIds,
			imtauth::IDocumentShareInfo::AccessLevel accessLevel,
			QString& errorMessage) const
{
	if (IsAccessCheckBypassed(gqlRequest)){
		return true;
	}

	if (CheckObjectAccessInScope(gqlRequest, objectIds, imtauth::SS_ACCESSIBLE, accessLevel)){
		return true;
	}

	// The objects of other organizations are reported as missing, not as forbidden
	errorMessage = accessLevel == imtauth::IDocumentShareInfo::DAL_VIEW
				? QStringLiteral("Object does not exist")
				: QStringLiteral("Object does not exist or the organization may not change it");

	return false;
}


QByteArrayList CObjectCollectionControllerCompBase::GetOwnObjectIds(const imtgql::CGqlRequest& gqlRequest, const QByteArrayList& objectIds) const
{
	// The documents of the organization of the session, or of the personal space of the user
	imtbase::TenantType ownerTenantType = imtbase::TT_ORGANIZATION;
	if (GetShareOwnerId(gqlRequest, ownerTenantType).isEmpty()){
		return QByteArrayList();
	}

	QByteArrayList retVal;
	for (const QByteArray& objectId : UniqueIds(objectIds)){
		if (CheckObjectAccessInScope(gqlRequest, {objectId}, imtauth::SS_OWN, imtauth::IDocumentShareInfo::DAL_OWNER)){
			retVal.append(objectId);
		}
	}

	return retVal;
}


imtbase::IOperationContext* CObjectCollectionControllerCompBase::CreateInsertOperationContext(
			const imtgql::CGqlRequest& gqlRequest,
			const QByteArray& objectId,
			const istd::IChangeable* objectPtr) const
{
	if (m_operationContextControllerCompPtr.IsValid()){
		return m_operationContextControllerCompPtr->CreateOperationContext("Create", objectId, objectPtr);
	}

	return CreateRequestOperationContext(gqlRequest);
}


bool CObjectCollectionControllerCompBase::CheckObjectAccessInScope(
			const imtgql::CGqlRequest& gqlRequest,
			const QByteArrayList& objectIds,
			imtauth::SharingScope sharingScope,
			imtauth::IDocumentShareInfo::AccessLevel accessLevel) const
{
	istd::TDelPtr<imtauth::CTenantFilterParam> tenantFilterPtr(CreateTenantFilterParam(gqlRequest));
	if (!tenantFilterPtr.IsValid()){
		return true;
	}

	return AreObjectsInSharingScope(*m_objectCollectionCompPtr, *tenantFilterPtr, objectIds, sharingScope, accessLevel);
}

bool CObjectCollectionControllerCompBase::CheckDocumentTransfer(
			const imtgql::CGqlRequest& /*gqlRequest*/,
			const QByteArray& /*objectId*/,
			const QByteArray& /*targetTenantId*/,
			imtbase::TenantType /*targetTenantType*/,
			QString& /*reason*/) const
{
	return true;
}


QString CObjectCollectionControllerCompBase::TranslateTransferText(const imtgql::CGqlRequest& gqlRequest, const QByteArray& text) const
{
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	const QByteArray languageId = gqlContextPtr != nullptr ? gqlContextPtr->GetLanguageId() : QByteArray();
	if (!m_translationManagerCompPtr.IsValid() || languageId.isEmpty()){
		return QString::fromUtf8(text);
	}

	return iqt::GetTranslation(m_translationManagerCompPtr.GetPtr(), text, languageId, QByteArrayLiteral("CObjectCollectionControllerCompBase"));
}


bool CObjectCollectionControllerCompBase::HoldsSpacePermissions(
			const imtgql::CGqlRequest& gqlRequest,
			const imtauthgql::ISpaceAccessProvider::SpaceAccess& access,
			const QByteArrayList& declaredPermissions,
			bool isOrganization) const
{
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	const bool hasRequestBoundary = gqlContextPtr != nullptr && gqlContextPtr->HasPermissionBoundary();
	if (declaredPermissions.isEmpty()){
		return !hasRequestBoundary && !access.hasPermissionBoundary;
	}

	const QByteArrayList applicablePermissions = imtauth::SelectApplicablePermissions(declaredPermissions, isOrganization);
	if (applicablePermissions.isEmpty()){
		return false;
	}

	const QByteArrayList heldPermissions = imtauthgql::CollectBoundedHeldPermissions(access, applicablePermissions, gqlContextPtr);

	if (m_checkPermissionCompPtr.IsValid()){
		return m_checkPermissionCompPtr->CheckPermission(heldPermissions, applicablePermissions);
	}

	for (const QByteArray& permission : applicablePermissions){
		if (imtauth::HasPermission(heldPermissions, permission)){
			return true;
		}
	}

	return false;
}


void CObjectCollectionControllerCompBase::AddImpliedSpacePermissions(
			const imtgql::CGqlRequest& gqlRequest,
			imtbase::TenantType tenantType,
			imtauthgql::ISpaceAccessProvider::SpaceAccess& access) const
{
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	imtlic::IProductInfo* productInfoPtr = gqlContextPtr != nullptr ? gqlContextPtr->GetProductInfo() : nullptr;

	QByteArrayList permissions = access.permissions;
	if (productInfoPtr != nullptr){
		permissions += imtlic::CollectImpliedPermissions(*productInfoPtr, access.permissions);
	}

	// Apply the target space's scope and both request boundaries after expanding permissions.
	if (tenantType == imtbase::TT_ORGANIZATION){
		permissions.removeIf([&access](const QByteArray& permission){
			return !imtauth::HasPermission(access.tenantPermissions, permission, false);
		});
	}

	if (gqlContextPtr != nullptr && gqlContextPtr->HasPermissionBoundary()){
		const QByteArrayList requestBoundary = gqlContextPtr->GetPermissionBoundary();
		const QSet<QByteArray> boundary(requestBoundary.cbegin(), requestBoundary.cend());
		permissions.removeIf([&boundary](const QByteArray& permission){ return !boundary.contains(permission); });
	}
	if (access.hasPermissionBoundary){
		const QSet<QByteArray> boundary(access.permissionBoundary.cbegin(), access.permissionBoundary.cend());
		permissions.removeIf([&boundary](const QByteArray& permission){ return !boundary.contains(permission); });
	}

	QByteArrayList uniquePermissions;
	for (const QByteArray& permission : std::as_const(permissions)){
		if (!uniquePermissions.contains(permission)){
			uniquePermissions.append(permission);
		}
	}
	access.permissions = uniquePermissions;
}


void CObjectCollectionControllerCompBase::TransferReadyDocuments(
			const imtgql::CGqlRequest& gqlRequest,
			const imtauth::IDocumentTenantTransfer::DocumentOwners& owners,
			const QHash<QByteArray, imtauth::DocumentShares>& sharesByObject,
			const QByteArray& targetTenantId,
			imtbase::TenantType targetTenantType,
			QList<sdl::V1_0::imtbase::CDocumentTransferItem>& items) const
{
	// The shares are made by the owner the document leaves: they go first, so that no partner keeps a document of another space
	QMap<QPair<QByteArray, int>, QByteArrayList> idsBySource;
	for (sdl::V1_0::imtbase::CDocumentTransferItem& item : items){
		if (item.status.value_or(QString()) != QStringLiteral("Ready")){
			continue;
		}

		const QByteArray objectId = item.objectId.value_or(QByteArray());
		if (!RevokeTransferredShares(gqlRequest, sharesByObject.value(objectId))){
			item.status = QStringLiteral("Failed");
			item.reason = TranslateTransferText(gqlRequest, QT_TRANSLATE_NOOP("CObjectCollectionControllerCompBase", "The shares of the document could not be revoked"));
			continue;
		}

		// A document without a space is under an empty source
		const imtauth::IDocumentTenantTransfer::DocumentOwner owner = owners.value(objectId);
		idsBySource[qMakePair(owner.tenantId, int(owner.tenantType))].append(objectId);
	}

	QByteArrayList movedIds;
	QSet<QByteArray> failedIds;
	for (auto it = idsBySource.cbegin(); it != idsBySource.cend(); ++it){
		istd::TDelPtr<imtbase::IOperationContext> operationContextPtr;
		if (m_operationContextControllerCompPtr.IsValid()){
			operationContextPtr.SetPtr(m_operationContextControllerCompPtr->CreateOperationContext("Transfer", it.value().join(';')));
		}
		else{
			operationContextPtr.SetPtr(CreateRequestOperationContext(gqlRequest));
		}

		// Only the documents still in the source move; the owners read again tell which did
		const bool isDone = it.key().first.isEmpty()
					? m_documentTenantTransferCompPtr->BindDocuments(
								it.value(),
								targetTenantId,
								targetTenantType,
								operationContextPtr.GetPtr())
					: m_documentTenantTransferCompPtr->TransferDocuments(
								it.value(),
								it.key().first,
								imtbase::TenantType(it.key().second),
								targetTenantId,
								targetTenantType,
								operationContextPtr.GetPtr());
		if (isDone){
			movedIds += it.value();
		}
		else{
			for (const QByteArray& objectId : it.value()){
				failedIds.insert(objectId);
			}
		}
	}

	imtauth::IDocumentTenantTransfer::DocumentOwners newOwners;
	const bool areOwnersRead = movedIds.isEmpty() || m_documentTenantTransferCompPtr->GetDocumentOwners(movedIds, newOwners);
	const QSet<QByteArray> movedIdSet(movedIds.cbegin(), movedIds.cend());

	for (sdl::V1_0::imtbase::CDocumentTransferItem& item : items){
		const QByteArray objectId = item.objectId.value_or(QByteArray());
		if (failedIds.contains(objectId)){
			item.status = QStringLiteral("Failed");
			item.reason = TranslateTransferText(gqlRequest, QT_TRANSLATE_NOOP("CObjectCollectionControllerCompBase", "The document could not be moved, e.g. the target space has one with the same key"));
			continue;
		}

		if (!movedIdSet.contains(objectId)){
			continue;
		}

		const imtauth::IDocumentTenantTransfer::DocumentOwner newOwner = newOwners.value(objectId);
		if (areOwnersRead && newOwner.tenantId == targetTenantId && newOwner.tenantType == targetTenantType){
			item.status = QStringLiteral("Done");

			// A share made while the document was moving is revoked as well; one left behind gives no access, its owner no longer holds the document
			if (m_documentShareManagerCompPtr.IsValid()){
				bool areSharesRead = true;
				const imtauth::DocumentShares shares = m_documentShareManagerCompPtr->GetDocumentShares(objectId, &areSharesRead);
				const imtauth::DocumentShares lateShares = SelectSharesByOwner(shares, owners.value(objectId).tenantId);
				if (!areSharesRead || !RevokeTransferredShares(gqlRequest, lateShares)){
					SendErrorMessage(0, QStringLiteral("The shares of the moved document '%1' could not be cleaned up").arg(QString::fromUtf8(objectId)), "CObjectCollectionControllerCompBase");
				}
			}

			CreateUserActionLog(objectId, QByteArray(), imtauth::IUserRecentAction::s_updateActionTypeId, gqlRequest);
		}
		else{
			item.status = QStringLiteral("Failed");
			item.reason = areOwnersRead
						? TranslateTransferText(gqlRequest, QT_TRANSLATE_NOOP("CObjectCollectionControllerCompBase", "The document was changed meanwhile"))
						: TranslateTransferText(gqlRequest, QT_TRANSLATE_NOOP("CObjectCollectionControllerCompBase", "The result of the transfer could not be read"));
		}
	}
}


bool CObjectCollectionControllerCompBase::RevokeTransferredShares(const imtgql::CGqlRequest& gqlRequest, const imtauth::DocumentShares& shares) const
{
	if (shares.isEmpty() || !m_documentShareManagerCompPtr.IsValid()){
		return true;
	}

	QByteArrayList shareIds;
	for (const imtauth::IDocumentShareInfoSharedPtr& sharePtr : shares){
		if (sharePtr.IsValid()){
			shareIds.append(sharePtr->GetShareId());
		}
	}

	if (!m_documentShareManagerCompPtr->RemoveShares(shareIds)){
		return false;
	}

	RecordShareEvents(m_contractDocumentJournalCompPtr.GetPtr(), gqlRequest, imtauth::IContractEventInfo::ET_DOCUMENT_SHARES_REVOKED, shares, false);

	return true;
}



bool CObjectCollectionControllerCompBase::CreateUserActionLog(
			const QByteArray& objectId,
			const QByteArray& objectTypeId,
			const QByteArray& actionTypeId,
			const imtgql::CGqlRequest& gqlRequest) const
{
	if (!m_userActionManagerCompPtr.IsValid()){
		return false;
	}

	if (!m_objectCollectionCompPtr.IsValid()){
		return false;
	}

	imtauth::IUserRecentAction::TargetInfo targetInfo;
	targetInfo.id = objectId;
	if (objectTypeId.isEmpty()){
		targetInfo.typeId = m_objectCollectionCompPtr->GetObjectTypeId(objectId);
	}
	else{
		targetInfo.typeId = objectTypeId;
	}

	const iprm::IOptionsList* optionsListPtr = m_objectCollectionCompPtr->GetObjectTypesInfo();
	if (optionsListPtr != nullptr){
		int optionsCount = optionsListPtr->GetOptionsCount();
		for (int i = 0; i < optionsCount; ++i){
			QByteArray optionId = optionsListPtr->GetOptionId(i);
			if (optionId == targetInfo.typeId){
				targetInfo.typeName = optionsListPtr->GetOptionName(i);
				break;
			}
		}
	}

	if (actionTypeId == imtauth::IUserRecentAction::s_deleteActionTypeId){
		targetInfo.name = "";
	}
	else{
		if (targetInfo.name.isEmpty()){
			targetInfo.name = m_objectCollectionCompPtr->GetElementInfo(targetInfo.id, imtbase::ICollectionInfo::ElementInfoType::EIT_NAME).toString();
		}

		if (targetInfo.name.isEmpty()){
			targetInfo.name = targetInfo.id;
		}
	}

	targetInfo.source = *m_collectionIdAttrPtr;

	imtauth::IUserRecentAction::ActionTypeInfo actionTypeInfo;
	actionTypeInfo.id = actionTypeId;
	if (actionTypeId == imtauth::IUserRecentAction::s_createActionTypeId){
		actionTypeInfo.name = QT_TR_NOOP(QStringLiteral("Create"));
		actionTypeInfo.description = QT_TR_NOOP(QStringLiteral("Object created"));
	}
	else if (actionTypeId == imtauth::IUserRecentAction::s_updateActionTypeId){
		actionTypeInfo.name = QT_TR_NOOP(QStringLiteral("Update"));
		actionTypeInfo.description = QT_TR_NOOP(QStringLiteral("Object changed"));
	}
	else if (actionTypeId == imtauth::IUserRecentAction::s_deleteActionTypeId){
		actionTypeInfo.name = QT_TR_NOOP(QStringLiteral("Delete"));
		actionTypeInfo.description = QT_TR_NOOP(QStringLiteral("Objects was deleted"));
	}

	imtauth::IUserRecentAction::UserInfo userInfo;
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr != nullptr){
		const imtauth::CIdentifiableUserInfo* userInfoPtr = dynamic_cast<const imtauth::CIdentifiableUserInfo*>(gqlContextPtr->GetUserInfo());
		if (userInfoPtr != nullptr){
			userInfo.id = userInfoPtr->GetObjectUuid();
			userInfo.name = userInfoPtr->GetName();
			if (gqlContextPtr->GetPrincipalKind() == imtgql::IGqlContext::PK_USER){
				imtbase::TenantType tenantType = imtbase::TT_ORGANIZATION;
				const QByteArray tenantId = imtgql::GetDataTenantId(*gqlContextPtr, tenantType);
				userInfo.scope = imtauth::IUserRecentAction::MakeScope(gqlContextPtr->GetProductId(), tenantType, tenantId);
			}
		}
	}

	return m_userActionManagerCompPtr->CreateUserAction(userInfo, actionTypeInfo, targetInfo);
}


} // namespace imtservergql
