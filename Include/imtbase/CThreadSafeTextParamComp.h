// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QRecursiveMutex>

// ACF includes
#include <iprm/CTextParamComp.h>


namespace imtbase
{


/**
	Text parameter that may be read by other threads while it is changed, e.g. a setting of a server read by the request
	threads and changed in the main thread. It is stored like iprm::CTextParamComp (tag "Text"), so it can take its
	place in a composition without a change of the settings files.
*/
class CThreadSafeTextParamComp: public iprm::CTextParamComp
{
public:
	typedef iprm::CTextParamComp BaseClass;

	I_BEGIN_COMPONENT(CThreadSafeTextParamComp);
	I_END_COMPONENT;

	// reimplemented (iprm::ITextParam)
	virtual QString GetText() const override;
	virtual void SetText(const QString& text) override;

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;

	// reimplemented (istd::IChangeable)
	virtual bool CopyFrom(const istd::IChangeable& object, CompatibilityMode mode = CM_WITHOUT_REFS) override;
	virtual bool IsEqual(const istd::IChangeable& object) const override;
	virtual istd::IChangeableUniquePtr CloneMe(CompatibilityMode mode = CM_WITHOUT_REFS) const override;
	virtual bool ResetData(CompatibilityMode mode = CM_WITHOUT_REFS) override;

private:
	/// Recursive: the observers notified in the writing thread may read the text
	mutable QRecursiveMutex m_mutex;
};


} // namespace imtbase


