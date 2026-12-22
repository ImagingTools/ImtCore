// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QRecursiveMutex>

// ACF includes
#include <iprm/CEnableableParamComp.h>


namespace imtbase
{


/**
	Switch that may be read by other threads while it is changed, e.g. a setting of a server read by the request
	threads and changed in the main thread. It is stored like iprm::CEnableableParamComp, so it can take its place
	in a composition without a change of the settings files.
*/
class CThreadSafeEnableableParamComp: public iprm::CEnableableParamComp
{
public:
	typedef iprm::CEnableableParamComp BaseClass;

	I_BEGIN_COMPONENT(CThreadSafeEnableableParamComp);
	I_END_COMPONENT;

	// reimplemented (iprm::IEnableableParam)
	virtual bool IsEnabled() const override;
	virtual bool SetEnabled(bool isEnabled = true) override;

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;

	// reimplemented (istd::IChangeable)
	virtual bool CopyFrom(const istd::IChangeable& object, CompatibilityMode mode = CM_WITHOUT_REFS) override;
	virtual istd::IChangeableUniquePtr CloneMe(CompatibilityMode mode = CM_WITHOUT_REFS) const override;

private:
	/// Recursive: the observers notified in the writing thread may read the switch
	mutable QRecursiveMutex m_mutex;
};


} // namespace imtbase


