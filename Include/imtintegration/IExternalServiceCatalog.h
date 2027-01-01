// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtintegration/IExternalServiceDescription.h>


namespace imtintegration
{


/**
	External services a product can work with, grouped by their purpose.

	\ingroup imtintegration
*/
class IExternalServiceCatalog: virtual public istd::IPolymorphic
{
public:
	struct Category
	{
		QByteArray id;
		QString name;

		/// The services of the category are language models. An organization may add compatible servers.
		bool isModelCategory = false;
	};

	typedef QList<Category> Categories;

	virtual Categories GetCategories() const = 0;
	virtual IExternalServiceDescription::Descriptions GetDescriptions() const = 0;
};


} // namespace imtintegration


