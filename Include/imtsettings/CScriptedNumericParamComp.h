// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QMutex>

// ACF includes
#include <icomp/CComponentBase.h>
#include <imod/CSingleModelObserverBase.h>

// ACF-Solutions includes
#include <imeas/CGeneralNumericConstraints.h>
#include <imeas/INumericValue.h>

// ImtCore includes
#include <imtsettings/IScriptedSettings.h>


namespace imtsettings
{


/**
	A numeric parameter of the settings described by a schema (IScriptedSettings), as an imeas::INumericValue
	of one value with the limits of the schema: for the components using the parameter and for the representation
	controllers of the GUI of the settings (ConstrainedIntegerParam).

	The value lives in the settings file of the schema. For a settings file of the ACF serialization holding the
	parameter (e.g. as part of a composed parameter set) it is stored under the "Text" tag, as a text parameter:
	an older version of the application finds the current value there. A value read from such a file is ignored.
	\ingroup Settings
*/
class CScriptedNumericParamComp:
			public icomp::CComponentBase,
			virtual public imeas::INumericValue,
			protected imod::CSingleModelObserverBase
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CScriptedNumericParamComp);
		I_REGISTER_INTERFACE(imeas::INumericValue);
		I_REGISTER_INTERFACE(iser::ISerializable);
		I_REGISTER_INTERFACE(istd::IChangeable);
		I_ASSIGN(m_settingsCompPtr, "Settings", "Settings described by a schema", true, "Settings");
		I_ASSIGN(m_pathAttrPtr, "Path", "Path of the parameter in the schema, e.g. Sessions/SessionLifetime", true, "");
		I_ASSIGN(m_defaultValueAttrPtr, "DefaultValue", "Value when the settings are not available", true, 0.0);
	I_END_COMPONENT;

	// reimplemented (imeas::INumericValue)
	virtual bool IsValueTypeSupported(ValueTypeId valueTypeId) const override;
	virtual const imeas::INumericConstraints* GetNumericConstraints() const override;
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

	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

private:
	double GetValue() const;

	/**
		Reads the limits of the schema at the first request: the settings are not available before the
		QCoreApplication of the application exists.
	*/
	void EnsureConstraints() const;

private:
	I_REF(IScriptedSettings, m_settingsCompPtr);
	I_ATTR(QByteArray, m_pathAttrPtr);
	I_ATTR(double, m_defaultValueAttrPtr);

	/// Limits of the schema, read once: the schema is part of the application
	mutable QMutex m_constraintsMutex;
	mutable imeas::CGeneralNumericConstraints m_constraints;
	mutable bool m_hasConstraints = false;
};


} // namespace imtsettings


