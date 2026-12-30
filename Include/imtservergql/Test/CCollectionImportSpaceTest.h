// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtTest/QtTest>


/**
	The space (an organization or a personal space) of a collection import: the import job has no request of its own, so the
	space of the request that started it travels with the job and the imported documents are created in it.
	Without it the imported documents would belong to no space and nobody but the superuser would see them.
*/
class CCollectionImportSpaceTest: public QObject
{
	Q_OBJECT

private slots:
	void ImportParamKeepsTheSpace();
	void SpaceSerializationFollowsTheVersion();
	void OperationContextIsCreatedForASpaceOnly();
	void SessionTakesTheSpaceOfTheRequest_data();
	void SessionTakesTheSpaceOfTheRequest();
	void SessionWithoutContextHasNoSpace();
	void JobParamsGetTheSpaceOfTheSession();
};
