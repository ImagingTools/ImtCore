// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QRecursiveMutex>

// ACF-Solutions includes
#include <imeas/CNumericParamsComp.h>


namespace imtbase
{


/**
	Single numeric value stored under the "Text" tag, as a text parameter is stored.
	A setting turned from a text parameter into a number keeps reading the saved settings files.
	The value may be read by other threads while it is changed, e.g. a session lifetime read by the request threads.
*/
class CTextStoredNumericParamComp: public imeas::CNumericParamsComp
{
public:
	typedef imeas::CNumericParamsComp BaseClass;

	I_BEGIN_COMPONENT(CTextStoredNumericParamComp);
	I_END_COMPONENT;

	// reimplemented (imeas::INumericValue)
	virtual imath::CVarVector GetComponentValue(ValueTypeId valueTypeId) const override;
	virtual imath::CVarVector GetValues() const override;
	virtual bool SetValues(const imath::CVarVector& values) override;

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;

	// reimplemented (istd::IChangeable)
	virtual bool CopyFrom(const istd::IChangeable& object, CompatibilityMode mode = CM_WITHOUT_REFS) override;

protected:
	// reimplemented (imod::CSingleModelObserverBase)
	virtual void OnUpdate(const istd::IChangeable::ChangeSet& changeSet) override;

private:
	/// Recursive: the observers notified in the writing thread may read the value
	mutable QRecursiveMutex m_mutex;
};


} // namespace imtbase


