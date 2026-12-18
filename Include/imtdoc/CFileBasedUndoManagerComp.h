// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QList>
#include <QtCore/QString>

// ACF includes
#include <iser/ISerializable.h>
#include <iser/IVersionInfo.h>
#include <ilog/TLoggerCompWrap.h>
#include <ifile/IFilePersistence.h>
#include <ifile/IFileNameParam.h>
#include <idoc/CDocumentStateComparator.h>
#include <idoc/IUndoManager.h>

// ImtCore includes
#include <imtbase/TModelUpdateBinder.h>
#include <imtdoc/IPersistentUndoManager.h>


namespace iser
{
class CArchiveTag;
}


namespace imtdoc
{


/**
	Implements multi-level UNDO mechanism based on storing complete object state at each step in files.

	Unlike \ref idoc::CSerializedUndoManagerComp, which keeps all undo/redo snapshots in memory, this
	component persists each document state to a separate file. Only two snapshots stay in memory: the
	document as it is now and the state stored by StoreDocumentState(), which is kept by the base class
	\ref idoc::CDocumentStateComparator, so the memory footprint does not grow with the history. This is
	well suited for large documents or long undo histories.

	A snapshot is the document serialized to a memory archive, with the version information of the
	comparator, as the memory archives of \ref idoc::CDocumentStateComparator. The comparator takes it from
	the optional \b VersionInfo; if it is not set, all version dependent data is skipped during the
	serialization of the document state. A change
	serializes the document once, after the change, and compares the snapshot with the one before the
	change: a change that left the document as it was is not recorded and writes no file. A recorded change
	writes the snapshot after the change to a file, and the snapshot before it unless a file already holds
	it. Undo and redo load a step file and keep its bytes as the snapshot of the document.

	A step file holds the bytes of a snapshot and has the extension \c snapshot. It is named \c Step_<n> with a
	number that no other step file of the document has, and is never renamed: the list that holds a step tells
	whether it is an undo or a redo step, not its file name. The numbers continue after the highest number of the
	loaded history. A history written before the snapshot format is not loaded: it is discarded and its step files
	are removed. Files backing steps that are no longer needed (for example when the redo list is cleared after a
	new change) are removed automatically, and step files that the loaded history does not refer to, e.g. left by
	a server that stopped before it saved its history, are removed when the document context is initialized.

	The steps are stored in a subdirectory of \b RootFolder identified by the document whose
	state is undone/redone: \c <RootFolder>/<DocumentTypeId>/<DocumentId>. The document identity
	must be provided via \ref imtdoc::IPersistentUndoManager::InitializeDocumentContext. Auto-persistence can be
	initialized by the owner through a component cast.
	The document type ID is optional
	and is simply omitted from the path (steps are then stored directly under
	\c <RootFolder>/<DocumentId>) if not provided.

	The complete undo/redo history can be persisted and restored using the iser::ISerializable interface.
	The observed document is not written into the archive itself: instead, the archive refers to the step file
	that holds its state at the current step and, when loading the history, the observed document is brought
	back to the content it had at the current step by deserializing it from the file corresponding to that step.
	The archive also refers to the step of the history that holds the state stored by StoreDocumentState(), if
	a step holds it. When the history is loaded, the snapshot of this step is set as the stored state of the
	comparator: a snapshot is serialized as the comparator stores a state, so the document is not loaded from it.
	If the history is loaded before a document is observed, this is done as soon as the document is attached. So after a restart the document
	compares equal to its stored state at the step it was stored at, whatever state it was opened with. A history
	written before this reference was kept, or without a step holding the stored state, still loads, and the
	document then keeps the state stored when it was opened. So does a history whose step holding the stored state
	was written with other version information, e.g. by an older version of the application: a snapshot written
	with other versions never compares equal to the document, so the state stored when it was opened is kept.
*/
class CFileBasedUndoManagerComp:
			public ilog::CLoggerComponentBase,
			public idoc::CDocumentStateComparator,
			virtual public imtdoc::IPersistentUndoManager,
			virtual public iser::ISerializable
{
public:
	typedef icomp::CComponentBase BaseClass;
	typedef idoc::CDocumentStateComparator BaseClass2;

	I_BEGIN_COMPONENT(CFileBasedUndoManagerComp);
		I_REGISTER_INTERFACE(idoc::IUndoManager);
		I_REGISTER_INTERFACE(idoc::IDocumentStateComparator);
		I_REGISTER_INTERFACE(imtdoc::IPersistentUndoManager);
		I_REGISTER_INTERFACE(imod::IObserver);
		I_REGISTER_INTERFACE(iser::ISerializable);
		I_ASSIGN(m_undoManagerPersistenceCompPtr, "UndoManagerPersistence", "Persistence used to serialize CFileBasedUndoManagerComp state", false, "UndoManagerPersistence");
		I_ASSIGN(m_rootFolderCompPtr, "RootFolder", "Root folder where the state of this undo manager and the document snapshots are stored", true, "RootFolder");
		I_ASSIGN(m_undoManagerFilePathCompPtr, "UndoManagerFilePath", "File path for serializing CFileBasedUndoManagerComp state", false, "UndoManagerFilePath");
		I_ASSIGN(m_versionInfoCompPtr, "VersionInfo", "Provide information about archive versions used to serialize the document state", false, "VersionInfo");
	I_END_COMPONENT;

	CFileBasedUndoManagerComp();

	// reimplemented (idoc::IUndoManager)
	virtual int GetAvailableUndoSteps() const override;
	virtual int GetAvailableRedoSteps() const override;
	virtual QString GetUndoLevelDescription(int stepIndex) const override;
	virtual QString GetRedoLevelDescription(int stepIndex) const override;
	virtual void ResetUndo() override;
	virtual bool DoUndo(int steps = 1) override;
	virtual bool DoRedo(int steps = 1) override;

	// reimplemented (imtdoc::IPersistentUndoManager)
	virtual void InitializeDocumentContext(const QByteArray& documentId, const QByteArray& documentTypeId) override;
	virtual void ResetHistory() override;
	virtual bool RemoveAllDocumentContexts() override;

	// reimplemented (idoc::IDocumentStateComparator)
	virtual bool StoreDocumentState() override;
	/**
		Not supported: the document is not changed and false is returned.
	*/
	virtual bool RestoreDocumentState() override;

	// reimplemented (imod::IObserver)
	virtual bool OnModelAttached(imod::IModel* modelPtr, istd::IChangeable::ChangeSet& changeMask) override;
	virtual bool OnModelDetached(imod::IModel* modelPtr) override;

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;

protected:
	struct UndoStep: virtual public iser::ISerializable
	{
		explicit UndoStep(const QString& filePath = QString());
		virtual ~UndoStep();

		const QString& GetFilePath() const;
		void SetAutoRemoveOnDestroy(bool value);
		/**
			Snapshot the step file holds; empty if the file cannot be read.
		*/
		QByteArray ReadData() const;

		// reimplemented (iser::ISerializable)
		virtual bool Serialize(iser::IArchive& archive) override;

		QString description;

	private:
		QString filePath;
		bool autoRemoveOnDestroy = true;
	};

	typedef std::shared_ptr<UndoStep> UndoStepPtr;
	typedef QList<UndoStepPtr> UndoList;

	bool DoListShift(int steps, UndoList& fromList, UndoList& toList);
	bool SerializeUndoList(
				iser::IArchive& archive,
				UndoList& undoList,
				const iser::CArchiveTag& listTag,
				const iser::CArchiveTag& stepTag) const;
	void RemoveStoredStepsFromDisk() const;
	void SetStepFileAutoRemoveEnabled(bool value);
	/**
		Write a snapshot to a new step file.
	*/
	UndoStep* CreateStep(const QByteArray& data);
	/**
		Load a step file into the object.
		\param data	the snapshot of the loaded object; empty for a step file written before the snapshot format.
	*/
	bool RestoreObject(const UndoStep& state, iser::ISerializable& object, QByteArray& data);
	bool LoadObject(const QByteArray& data, iser::ISerializable& object) const;
	/**
		Snapshot of the document as it is now; the document is serialized only if it is not known.
		Empty if the document cannot be serialized.
	*/
	const QByteArray& GetDocumentData() const;
	/**
		Write a step file of the document as it is now, unless one is known.
	*/
	void UpdateDocumentState();
	void RestoreObservedObject(const UndoStepPtr& statePtr);
	/**
		Step of the history whose file is \c filePath; empty if no step holds this file.
	*/
	UndoStepPtr FindStep(const QString& filePath) const;
	/**
		Set the snapshot of the step holding the stored state as the stored state of the comparator.
		The document must be observed.
	*/
	void RestoreStoredDocumentState();
	/**
		Check if the document is at its stored state and no step holds the stored state.
	*/
	bool IsStoredStateWithoutStep() const;
	/**
		Check if the snapshot was written with the version information of the comparator.
	*/
	bool IsCurrentVersionSnapshot(const QByteArray& data) const;
	/**
		Path of a new step file, named with the next step number that no file in the storage directory has.
		The storage directory is created if it does not exist; empty if it cannot be created.
	*/
	QString CreateStepFilePath();
	/**
		Set the next step number after the highest number of the step files of the history.
	*/
	void UpdateNextStepNumber();
	/**
		Remove the step files in the storage directory that no step of the history refers to.
	*/
	void RemoveOrphanStepFiles() const;
	/**
		Number of the step file \c Step_<n>; -1 if the file is not named so, e.g. written before the step numbers.
	*/
	static int GetStepNumber(const QString& filePath);
	QString GetStorageDirectoryPath() const;
	QString GetPersistenceFileExtension(ifile::IFilePersistence* persistencePtr) const;
	QString GetUndoManagerFilePath() const;
	void OnUndoManagerStateChanged(const istd::IChangeable::ChangeSet& changeSet, const istd::IChangeable* objectPtr);

	// reimplemented (imod::TSingleModelObserverBase<iser::ISerializable>)
	virtual iser::ISerializable* CastFromModel(imod::IModel* modelPtr) const override;

	// reimplemented (imod::IObserver)
	virtual void BeforeUpdate(imod::IModel* modelPtr) override;
	virtual void AfterUpdate(imod::IModel* modelPtr, const istd::IChangeable::ChangeSet& changeSet) override;

	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

private:
	I_REF(ifile::IFilePersistence, m_undoManagerPersistenceCompPtr);
	I_REF(ifile::IFileNameParam, m_rootFolderCompPtr);
	I_REF(ifile::IFileNameParam, m_undoManagerFilePathCompPtr);
	I_REF(iser::IVersionInfo, m_versionInfoCompPtr);

	UndoList m_undoList;
	UndoList m_redoList;

	/**
		Step whose file holds the document before the change in progress, if a file holds it.
	*/
	UndoStepPtr m_beginStatePtr;
	/**
		Snapshot of the document before the change in progress; empty while no change is in progress.
	*/
	QByteArray m_beginData;

	/**
		Number of the next step file \c Step_<n> of the document.
	*/
	int m_nextStepNumber;
	/**
		Step whose file holds the document as it is now; empty if no file holds it. It is the current state of the
		history: a history is saved with it and loaded into it. A history loaded while no document is observed keeps
		its current state here until a document is attached.
	*/
	UndoStepPtr m_documentStatePtr;
	/**
		Snapshot of the document as it is now; empty if it is not known.
	*/
	mutable QByteArray m_documentData;
	/**
		Step of the history holding the state stored by StoreDocumentState(); expired if no step holds it.
		The step is not kept alive by this reference: a step that leaves the history no longer holds the stored state.
	*/
	std::weak_ptr<UndoStep> m_storedStateStepPtr;
	/**
		The history was loaded while no document was observed: the stored state is restored when a document is attached.
	*/
	bool m_isStoredStatePending;
	/**
		The document before the change in progress is at its stored state and no step holds the stored state.
	*/
	bool m_isBeginStateStored;

	bool m_isBlocked;
	bool m_isDestroying;
	bool m_isInitialized;

	QByteArray m_documentId;
	QByteArray m_documentTypeId;

	imtbase::TModelUpdateBinder<istd::IChangeable, CFileBasedUndoManagerComp> m_modelObserver;
};


} // namespace imtdoc
