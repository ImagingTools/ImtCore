// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imttaggql/CTagPermissionsProviderComp.h>


// ACF includes
#include <istd/TDelPtr.h>

// ImtCore includes
#include <imtlic/CFeatureInfo.h>


namespace imttaggql
{


// public methods

// reimplemented (imtlic::IFeatureInfoProvider)

imtlic::IFeatureInfoSharedPtr CTagPermissionsProviderComp::GetFeatureInfo(const QByteArray& featureId) const
{
	imtlic::IFeatureInfoSharedPtr direct = m_featureCollection.GetFeatureInfo(featureId);
	if (direct.IsValid()){
		return direct;
	}

	return m_featureCollection.FindFeatureById(featureId);
}


const imtbase::ICollectionInfo& CTagPermissionsProviderComp::GetFeatureList() const
{
	return m_featureCollection.GetFeatureList();
}


// protected methods

// reimplemented (icomp::CComponentBase)

void CTagPermissionsProviderComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	// The feature path of a sub-feature is built from the ids of its parents, so the "Tags" feature with
	// the "View", "Assign" and "Manage" sub-features gives the paths checked by the tag controllers
	istd::TDelPtr<imtlic::CFeatureInfo> tagsPtr(CreatePermission(
				QByteArrayLiteral("Tags"),
				QT_TRANSLATE_NOOP("Feature", "Tags"),
				QT_TRANSLATE_NOOP("Feature", "Provides access to the tags.")));

	AddPermission(*tagsPtr, QByteArrayLiteral("View"),
				QT_TRANSLATE_NOOP("Feature", "View Tags"),
				QT_TRANSLATE_NOOP("Feature", "Allows seeing the tag catalog and the tags of objects."));
	AddPermission(*tagsPtr, QByteArrayLiteral("Assign"),
				QT_TRANSLATE_NOOP("Feature", "Assign Tags"),
				QT_TRANSLATE_NOOP("Feature", "Allows adding tags to objects and removing them."));
	AddPermission(*tagsPtr, QByteArrayLiteral("Manage"),
				QT_TRANSLATE_NOOP("Feature", "Manage Tags"),
				QT_TRANSLATE_NOOP("Feature", "Allows creating, changing and deleting the tags of the organization."));

	m_featureCollection.InsertNewObject("FeatureInfo", "", "", tagsPtr.GetPtr());
}


// private static methods

imtlic::CFeatureInfo* CTagPermissionsProviderComp::CreatePermission(
			const QByteArray& featureId,
			const QString& name,
			const QString& description)
{
	imtlic::CFeatureInfo* featureInfoPtr = new imtlic::CFeatureInfo;
	featureInfoPtr->SetFeatureId(featureId);
	featureInfoPtr->SetFeatureName(name);
	featureInfoPtr->SetFeatureDescription(description);
	featureInfoPtr->SetOptional(false);
	featureInfoPtr->SetIsPermission(true);

	return featureInfoPtr;
}


void CTagPermissionsProviderComp::AddPermission(
			imtlic::CFeatureInfo& parent,
			const QByteArray& featureId,
			const QString& name,
			const QString& description)
{
	parent.InsertSubFeature(imtlic::IFeatureInfo::FeatureInfoPtr(CreatePermission(featureId, name, description)));
}


} // namespace imttaggql


