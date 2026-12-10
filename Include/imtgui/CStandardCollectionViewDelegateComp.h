// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <icomp/CComponentBase.h>
#include <ifile/IFileMetaInfoProvider.h>
#include <iqtgui/IIconProvider.h>
#include <iqtgui/IDialog.h>

// ImtCore includes
#include <imtgui/CObjectCollectionViewDelegate.h>


namespace imtgui
{


/**
	\ingroup Collection
*/
class CStandardCollectionViewDelegateComp:
			public CObjectCollectionViewDelegate,
			public icomp::CComponentBase
{
	Q_OBJECT
public:
	typedef icomp::CComponentBase BaseClass;
	typedef CObjectCollectionViewDelegate BaseClass2;

	I_BEGIN_COMPONENT(CStandardCollectionViewDelegateComp);
		I_REGISTER_INTERFACE(ibase::ICommandsProvider);
		I_REGISTER_INTERFACE(imtgui::ICollectionViewDelegate);
		I_ASSIGN(m_objectTypeIdAttrPtr, "ObjectTypeId", "Type-ID supported by this delegate", true, "ObjectTypeId");
		I_ASSIGN(m_statusIconsProviderCompPtr, "StatusIcons", "Icons for delegate visual status", false, "StatusIcons");
		I_ASSIGN(m_editDialogCompPtr, "EditDialog", "Dialog used for editing the collection items", false, "EditDialog");
		I_ASSIGN_TO(m_editDialogObserverCompPtr, m_editDialogCompPtr, true);
		I_ASSIGN(m_useCompressorAttrPtr, "UseCompressor", "If enable, use ZIP-compression for import/export of objects", true, true);
		I_ASSIGN(m_isExportSupportedAttrPtr, "ExportSupported", "If enable, export command will be enabled", true, true);
		I_ASSIGN(m_isImportSupportedAttrPtr, "ImportSupported", "If enable, import command will be enabled", true, true);
		I_ASSIGN(m_documentChangeGeneratorCompPtr, "DocumentChangeGenerator", "Generator for the changes of a document, used by the revision dialog to show the changelog of a revision and to compare revisions", false, "DocumentChangeGenerator");
	I_END_COMPONENT;

	CStandardCollectionViewDelegateComp();

	// reimplemented (ICollectionViewDelegate)
	virtual QByteArray GetSupportedTypeId() const override;
	virtual bool InitializeDelegate(imtbase::IObjectCollection* collectionPtr, iqtgui::IGuiObject* parentGuiPtr, const iprm::IParamsSet* filterParamsPtr) override;
	virtual bool OpenDocumentEditor(const QByteArray& objectId, const QByteArray& viewTypeId = QByteArray()) const override;
	virtual bool IsCommandSupported(int commandId) const override;

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;

	// reimplemented (CObjectCollectionViewDelegate)
	virtual void SetupCommands() override;
	virtual bool IsBundlePersistenceSupported(ifile::IFileTypeInfo::QueryFlags flags) const;

	// reimplemented (iqtgui::TDesignSchemaHandlerWrap)
	virtual void OnDesignSchemaChanged(const QByteArray& themeId) override;

	// reimplemented (ibase::TLocalizableWrap)
	virtual void OnLanguageChanged() override;

protected Q_SLOTS:
	virtual void OnEdit();

protected:
	iqtgui::CHierarchicalCommand m_editContentsCommand;

private:
	void InitializeVisualStatus();

private:
	/**
		If enable, use ZIP-compression for import/export of objects.
	*/
	I_ATTR(bool, m_useCompressorAttrPtr);

	I_ATTR(QByteArray, m_objectTypeIdAttrPtr);
	I_REF(iqtgui::IIconProvider, m_statusIconsProviderCompPtr);

	I_REF(iqtgui::IDialog, m_editDialogCompPtr);
	I_REF(imod::IObserver, m_editDialogObserverCompPtr);

	I_ATTR(bool, m_isExportSupportedAttrPtr);
	I_ATTR(bool, m_isImportSupportedAttrPtr);
	I_REF(imtbase::IDocumentChangeGenerator, m_documentChangeGeneratorCompPtr);

private:
	idoc::MetaInfoPtr m_selectedMetaInfoPtr;
};


} // namespace imtgui


