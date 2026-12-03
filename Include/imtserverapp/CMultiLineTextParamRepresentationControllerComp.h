// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtserverapp/CTextParamRepresentationControllerComp.h>


namespace imtserverapp
{


/**
	Edits a text parameter in a field of several lines, e.g. a notification or a list with one entry per line.
*/
class CMultiLineTextParamRepresentationControllerComp: public CTextParamRepresentationControllerComp
{
public:
	typedef CTextParamRepresentationControllerComp BaseClass;

	I_BEGIN_COMPONENT(CMultiLineTextParamRepresentationControllerComp)
		I_REGISTER_INTERFACE(IJsonRepresentationController);
	I_END_COMPONENT;


protected:
	// reimplemented (TJsonRepresentationControllerWrap<sdl::V1_0::imtbase::CTextParam>)
	virtual QByteArray GetTypeId() const override;
};


} // namespace imtserverapp


