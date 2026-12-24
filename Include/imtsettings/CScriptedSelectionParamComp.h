// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QList>
#include <QtCore/QMutex>

// ACF includes
#include <iprm/IOptionsList.h>
#include <iprm/ISelectionParam.h>

// ImtCore includes
#include <imtsettings/CScriptedParamCompBase.h>


namespace imtsettings
{


/**
	An enum parameter of the settings described by a schema (IScriptedSettings) as an iprm::ISelectionParam: for the
	components using the parameter and for the representation controllers of the GUI of the settings (SelectionParam).
	The options are those of the schema, in their order, and the adapter is the list of them (iprm::IOptionsList,
	with their IDs). The settings file holds the ID of the selected option.

	Without the settings (e.g. without the settings resources) the options are those of FallbackOptions, if given,
	and DefaultOptionId is selected; nothing can be selected then.

	For a settings file of the ACF serialization holding the parameter (e.g. as part of a composed parameter set) the
	selection is stored under the tags of iprm::CSelectionParam ("Index", "OptionId"): an older version of the
	application finds the current selection there. A selection read from such a file is ignored. With ArchiveOptions
	the options follow under the tags of iprm::COptionsManager ("Options", "OptionInfo"): a parameter of an older
	version that keeps its options with the selection (e.g. imtcom::CStaticOptionList) does not read the file without
	them.
	\ingroup Settings
*/
class CScriptedSelectionParamComp:
			public CScriptedParamCompBase,
			virtual public iprm::ISelectionParam,
			virtual public iprm::IOptionsList
{
public:
	typedef CScriptedParamCompBase BaseClass;

	I_BEGIN_COMPONENT(CScriptedSelectionParamComp);
		I_REGISTER_INTERFACE(iprm::ISelectionParam);
		I_REGISTER_INTERFACE(iprm::IOptionsList);
		I_REGISTER_INTERFACE(iser::ISerializable);
		I_REGISTER_INTERFACE(istd::IChangeable);
		I_ASSIGN(m_defaultOptionIdAttrPtr, "DefaultOptionId", "ID of the option selected when the settings are not available", false, "");
		I_ASSIGN(m_fallbackOptionsCompPtr, "FallbackOptions", "Options when the settings are not available, e.g. those of the parameter before the schema", false, "FallbackOptions");
		I_ASSIGN(m_archiveOptionsAttrPtr, "ArchiveOptions", "Store the options with the selection in a settings file of the ACF serialization, as iprm::COptionsManager does (e.g. imtcom::CStaticOptionList replaced by the adapter)", true, false);
	I_END_COMPONENT;

	// reimplemented (iprm::ISelectionParam)
	virtual const iprm::IOptionsList* GetSelectionConstraints() const override;
	virtual int GetSelectedOptionIndex() const override;
	virtual bool SetSelectedOptionIndex(int index) override;
	virtual iprm::ISelectionParam* GetSubselection(int index) const override;

	// reimplemented (iprm::IOptionsList)
	virtual int GetOptionsFlags() const override;
	virtual int GetOptionsCount() const override;
	virtual QString GetOptionName(int index) const override;
	virtual QString GetOptionDescription(int index) const override;
	virtual QByteArray GetOptionId(int index) const override;
	virtual bool IsOptionEnabled(int index) const override;

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;

	// reimplemented (istd::IChangeable)
	virtual bool CopyFrom(const istd::IChangeable& object, CompatibilityMode mode = CM_WITHOUT_REFS) override;

private:
	struct Option
	{
		QByteArray id;
		QString name;
		QString description;
	};

	/**
		The options of the schema and its default; false while the settings are not available.
	*/
	bool EnsureOptions() const;

	/**
		The options under the tags of iprm::COptionsManager (ArchiveOptions); those read are ignored.
	*/
	bool SerializeOptions(iser::IArchive& archive) const;

	/**
		Index of the option of the schema with the ID, else -1.
	*/
	int FindOption(const QByteArray& optionId) const;

	I_ATTR(QByteArray, m_defaultOptionIdAttrPtr);
	I_REF(iprm::IOptionsList, m_fallbackOptionsCompPtr);
	I_ATTR(bool, m_archiveOptionsAttrPtr);

	mutable QMutex m_mutex;
	mutable QList<Option> m_options;
	mutable QByteArray m_defaultOptionId;
	mutable bool m_hasOptions = false;
};


} // namespace imtsettings


