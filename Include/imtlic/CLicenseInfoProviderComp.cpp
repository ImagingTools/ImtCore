// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtlic/CLicenseInfoProviderComp.h>


// ImtCore includes
#include <imtauth/CollectionSelection.h>
#include <imtbase/CCollectionInfo.h>
#include <imtlic/IProductLicensingInfo.h>
#include <imtlic/ILicenseDefinition.h>


namespace imtlic
{


// public methods

// reimplemented (ILicenseInfoProvider)

const imtbase::ICollectionInfo& CLicenseInfoProviderComp::GetLicenseList() const
{
	static imtbase::CCollectionInfo retVal;

	return retVal;
}


istd::TUniqueInterfacePtr<imtlic::ILicenseDefinition> CLicenseInfoProviderComp::GetLicenseInfo(const QByteArray& licenseId) const
{
	istd::TUniqueInterfacePtr<imtlic::ILicenseDefinition> retVal;
	imtauth::CollectionSelection::ReadObjects(
				*m_productCollectionCompPtr,
				imtauth::CollectionSelection::FilterExpression(),
				[&](const QByteArray& /*productId*/, const imtbase::IObjectCollection::DataPtr& dataPtr){
					const imtlic::IProductLicensingInfo* productPtr = dynamic_cast<const imtlic::IProductLicensingInfo*>(dataPtr.GetPtr());
					if (productPtr != nullptr && !retVal.IsValid()){
						istd::TUniqueInterfacePtr<imtlic::ILicenseDefinition> licenseInfoPtr = productPtr->GetLicenseInfo(licenseId);
						if (licenseInfoPtr.IsValid()){
							retVal.MoveCastedPtr(licenseInfoPtr->CloneMe());
						}
					}

					return true;
				});

	return retVal;
}


} // namespace imtlic


