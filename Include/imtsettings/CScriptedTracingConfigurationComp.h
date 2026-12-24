// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QMap>
#include <QtCore/QMutex>

// ACF includes
#include <ilog/ITracingConfiguration.h>
#include <iser/ISerializable.h>

// ImtCore includes
#include <imtsettings/CScriptedParamCompBase.h>


namespace imtsettings
{


/**
	The tracing level (ilog::ITracingConfiguration) as an enum parameter of the settings described by a schema
	(IScriptedSettings): the level is the "value" of the selected option, e.g. -1 for "off".
	The level is asked for each verbose message, so it is kept until the settings change. A level that is the value of
	no option is not set. For a settings file of the ACF serialization holding the parameter (e.g. as part of a composed
	parameter set) the level is stored under the tag of ilog::CTracingConfigurationComp: an older version of the
	application finds the current level there. A level read from such a file is ignored.

	\ingroup Settings
*/
class CScriptedTracingConfigurationComp:
			public CScriptedParamCompBase,
			virtual public ilog::ITracingConfiguration,
			virtual public iser::ISerializable
{
public:
	typedef CScriptedParamCompBase BaseClass;

	I_BEGIN_COMPONENT(CScriptedTracingConfigurationComp);
		I_REGISTER_INTERFACE(ilog::ITracingConfiguration);
		I_REGISTER_INTERFACE(iser::ISerializable);
		I_REGISTER_INTERFACE(istd::IChangeable);
		I_ASSIGN(m_defaultTracingLevelAttrPtr, "DefaultTracingLevel", "Level when the settings are not available, -1 tracing off", true, -1);
	I_END_COMPONENT;

	// reimplemented (ilog::ITracingConfiguration)
	virtual int GetTracingLevel() const override;
	virtual void SetTracingLevel(int tracingLevel) override;

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;

	// reimplemented (istd::IChangeable)
	virtual bool CopyFrom(const istd::IChangeable& object, CompatibilityMode mode = CM_WITHOUT_REFS) override;

protected:
	// reimplemented (imod::CSingleModelObserverBase)
	virtual void OnUpdate(const istd::IChangeable::ChangeSet& changeSet) override;

private:
	/**
		Levels of the options by their IDs, from the schema; false while the settings are not available.
	*/
	bool EnsureOptionLevels() const;

	I_ATTR(int, m_defaultTracingLevelAttrPtr);

	mutable QMutex m_mutex;
	mutable QMap<QString, int> m_optionLevels;
	mutable bool m_hasOptionLevels = false;
	mutable int m_tracingLevel = -1;
	mutable bool m_isTracingLevelKnown = false;
	/// Counts the changes of the settings: a level read before a change is not kept
	quint64 m_changeCount = 0;
};


} // namespace imtsettings


