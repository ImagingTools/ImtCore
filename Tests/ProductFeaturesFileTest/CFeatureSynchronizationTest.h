// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	A change of a feature by CFeatureCollectionControllerComp reaches every product and license that has the feature.
*/
class CFeatureSynchronizationTest: public QObject
{
	Q_OBJECT

private Q_SLOTS:
	void testUpdatedFeature_IsWrittenIntoAllProducts();
	void testUpdatedFeature_IsWrittenIntoAllLicenses();
	void testUpdatedFeature_KeepsOptionalPartsOfProducts();
	void testRemovedFeature_IsRemovedFromAllProductsAndLicenses();
};
