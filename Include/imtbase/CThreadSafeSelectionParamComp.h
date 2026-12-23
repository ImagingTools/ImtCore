// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QRecursiveMutex>

// ACF includes
#include <iprm/CSelectionParamComp.h>


namespace imtbase
{


/**
	Selection that may be read by other threads while it is changed, e.g. a setting of a server read by the request
	threads and changed in the main thread.
	It is stored like iprm::CSelectionParamComp, so it can take its place in a composition without a change of the
	settings files
*/
class CThreadSafeSelectionParamComp: public iprm::CSelectionParamComp
{
public:
	typedef iprm::CSelectionParamComp BaseClass;

	I_BEGIN_COMPONENT(CThreadSafeSelectionParamComp);
	I_END_COMPONENT;

	// reimplemented (iprm::ISelectionParam)
	virtual int GetSelectedOptionIndex() const override;
	virtual bool SetSelectedOptionIndex(int index) override;

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;

	// reimplemented (istd::IChangeable)
	virtual bool CopyFrom(const istd::IChangeable& object, CompatibilityMode mode = CM_WITHOUT_REFS) override;
	virtual istd::IChangeableUniquePtr CloneMe(CompatibilityMode mode = CM_WITHOUT_REFS) const override;

private:
	/// Recursive: the observers notified in the writing thread may read the selection
	mutable QRecursiveMutex m_mutex;
};


} // namespace imtbase
