// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtcache/Test/CSimPagedCollectionComp.h>


// STL includes
#include <algorithm>

// ACF includes
#include <ilog/CMessage.h>
#include <iprm/CNameParam.h>
#include <iprm/TParamsPtr.h>
#include <istd/TSingleFactory.h>

// ImtCore includes
#include <imtbase/CObjectCollectionMetaInfo.h>


void CSimPagedCollectionComp::SetItem(const QByteArray& itemId, const QString& name, const QDateTime& changedAt)
{
	m_items.removeIf([&itemId](const Item& item){
		return item.id == itemId;
	});
	m_items.append({itemId, name, changedAt});

	std::sort(m_items.begin(), m_items.end(), [](const Item& left, const Item& right){
		return left.changedAt != right.changedAt ? left.changedAt < right.changedAt : left.id < right.id;
	});
}


void CSimPagedCollectionComp::RemoveItem(const QByteArray& itemId)
{
	m_items.removeIf([&itemId](const Item& item){
		return item.id == itemId;
	});
}


int CSimPagedCollectionComp::GetPageCount() const
{
	return m_pageCount;
}


// reimplemented (imtbase::IObjectCollection)

imtbase::IObjectCollectionUniquePtr CSimPagedCollectionComp::CreateSubCollection(
			int /*offset*/,
			int count,
			const iprm::IParamsSet* selectionParamsPtr) const
{
	iprm::TParamsPtr<imtbase::IComplexCollectionFilter> filterPtr(selectionParamsPtr, QByteArrayLiteral("ComplexFilter"), false);

	imtbase::CObjectCollection* pagePtr = new imtbase::CObjectCollection;
	imtbase::IObjectCollectionUniquePtr retVal(pagePtr);
	pagePtr->RegisterFactory<istd::TSingleFactory<istd::IChangeable, iprm::CNameParam>>(QByteArrayLiteral("Item"));

	int givenCount = 0;
	for (const Item& item : m_items){
		if (givenCount >= count){
			break;
		}

		if (filterPtr.IsValid() && !IsAccepted(item, filterPtr->GetFilterExpression())){
			continue;
		}

		imtbase::CObjectCollectionMetaInfo metaInfo;
		metaInfo.SetMetaInfo(imtbase::ICollectionInfo::MIT_LAST_OPERATION_TIME, item.changedAt);
		pagePtr->InsertNewObject(
					QByteArrayLiteral("Item"),
					item.name,
					QString(),
					nullptr,
					item.id,
					nullptr,
					&metaInfo);
		++givenCount;
	}

	++m_pageCount;
	if (onPageGiven){
		onPageGiven(m_pageCount);
	}

	return retVal;
}


// reimplemented (imtbase::ICollectionInfo)

int CSimPagedCollectionComp::GetElementsCount(const iprm::IParamsSet* /*selectionParamsPtr*/, ilog::IMessageConsumer* /*logPtr*/) const
{
	return m_items.size();
}


imtbase::ICollectionInfo::Ids CSimPagedCollectionComp::GetElementIds(
			int /*offset*/,
			int /*count*/,
			const iprm::IParamsSet* /*selectionParamsPtr*/,
			ilog::IMessageConsumer* logPtr) const
{
	Ids retVal;
	if (isIdReadFailing){
		if (logPtr != nullptr){
			logPtr->AddMessage(ilog::IMessageConsumer::MessagePtr(new ilog::CMessage(
						istd::IInformationProvider::IC_ERROR,
						0,
						QStringLiteral("The element list could not be read"),
						QStringLiteral("CSimPagedCollectionComp"))));
		}

		return retVal;
	}

	for (const Item& item : m_items){
		retVal.push_back(item.id);
	}

	return retVal;
}


// private static methods

bool CSimPagedCollectionComp::IsAccepted(const Item& item, const imtbase::IComplexCollectionFilter::FilterExpression& expression)
{
	using Filter = imtbase::IComplexCollectionFilter;

	QList<bool> results;
	for (const Filter::FieldFilter& fieldFilter : expression.fieldFilters){
		// The times are ISO texts of the same form, so they compare as texts
		const QByteArray value = fieldFilter.fieldId == QByteArrayLiteral("LastModified") ? item.changedAt.toString(Qt::ISODateWithMs).toUtf8() : item.id;
		const QByteArray filterValue = fieldFilter.filterValue.toByteArray();
		results << (fieldFilter.filterOperation == Filter::FO_GREATER ? value > filterValue : value == filterValue);
	}

	for (const Filter::FilterExpression& childExpression : expression.filterExpressions){
		results << IsAccepted(item, childExpression);
	}

	return expression.logicalOperation == Filter::LO_OR ? results.contains(true) : !results.contains(false);
}

