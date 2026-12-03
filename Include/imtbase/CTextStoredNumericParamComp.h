// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF-Solutions includes
#include <imeas/CNumericParamsComp.h>


namespace imtbase
{


/**
	Single numeric value stored under the "Text" tag, as a text parameter is stored.
	A setting turned from a text parameter into a number keeps reading the saved settings files.
*/
class CTextStoredNumericParamComp: public imeas::CNumericParamsComp
{
public:
	typedef imeas::CNumericParamsComp BaseClass;

	I_BEGIN_COMPONENT(CTextStoredNumericParamComp);
	I_END_COMPONENT;

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;
};


} // namespace imtbase


