// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QList>
#include <QtCore/QString>

// ACF includes
#include <iser/ISerializable.h>
#include <imod/TSingleModelObserverBase.h>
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
	document as it is now and the state stored by StoreDocumentState(), so the memory footprint does not
	grow with the history. This is well suited for large documents or long undo histories.

	A snapshot is the document serialized to a memory archive, with the version information of the
	comparator (none by default), as the memory archives of \ref idoc::CDocumentStateComparator. A change
	serializes the document once, after the change, and compares the snapshot with the one before the
	change: a change that left the document as it was is not recorded and writes no file. A recorded change
	writes the snapshot after the change to a file, and the snapshot before it unless a file already holds
	it. Undo and redo load a step file and keep its bytes as the snapshot of the document. The check whether
	the document differs from its stored state compares the two snapshots in memory: it serializes the
	document only when no snapshot of it is known, e.g. after a change marked \c CF_NO_UNDO.

	A step file holds the bytes of a snapshot and has the extension \c snapshot. It is named when it is
	written and never renamed: \c Undo_<n> holds the document at step n, the position it takes in the undo
	list, \c Redo_<n> a state written by an undo for position n of the redo list, and \c CurrentState a state
	written for the history or for StoreDocumentState() when no step file holds the document. Step files of
	histories written before the snapshot format are read with \b DocumentPersistence. Files backing steps
	that are no longer needed (for example when the redo list is cleared after a new change) are removed
	automatically.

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
	The archive also refers to the step file of the state stored by StoreDocumentState(), usually a step of the
	history, so after a restart the document compares equal to its stored state at the step it was stored at,
	whatever state it was opened with. A history written before this reference was kept still loads, and the
	document then keeps the state stored when it was opened.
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
		I_ASSIGN(m_documentPersistenceCompPtr, "DocumentPersistence", "Persistence reading the step files of histories written before the snapshot format", true, "DocumentPersistence");
		I_ASSIGN(m_undoManagerPersistenceCompPtr, "UndoManagerPersistence", "Persistence used to serialize CFileBasedUndoManagerComp state", false, "UndoManagerPersistence");
		I_ASSIGN(m_rootFolderCompPtr, "RootFolder", "Root folder where the state of this undo manager and the document snapshots are stored", true, "RootFolder");
		I_ASSIGN(m_undoManagerFilePathCompPtr, "UndoManagerFilePath", "File path for serializing CFileBasedUndoManagerComp state", false, "UndoManagerFilePath");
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
	virtual bool HasStoredDocumentState() const override;
	virtual bool StoreDocumentState() override;
	virtual DocumentChangeFlag GetDocumentChangeFlag() const override;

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
			Snapshot the step file holds; empty if the file cannot be read or was written before the snapshot format.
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
	UndoStep* CreateStep(const QByteArray& data, const QString& stepFileName);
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
		Take the state stored by StoreDocumentState() from a step file of a loaded history.
	*/
	void LoadStoredState(const QString& filePath);
	QString CreateStepFilePath(const QString& stepFileName) const;
	QString GetStorageDirectoryPath() const;
	QString GetPersistenceFileExtension(ifile::IFilePersistence* persistencePtr) const;
	QString GetUndoManagerFilePath() const;
	void OnUndoManagerStateChanged(const istd::IChangeable::ChangeSet& changeSet, const istd::IChangeable* objectPtr);

	// reimplemented (idoc::IDocumentStateComparator)
	virtual bool RestoreDocumentState() override;

	// reimplemented (imod::TSingleModelObserverBase<iser::ISerializable>)
	virtual iser::ISerializable* CastFromModel(imod::IModel* modelPtr) const override;

	// reimplemented (imod::IObserver)
	virtual void BeforeUpdate(imod::IModel* modelPtr) override;
	virtual void AfterUpdate(imod::IModel* modelPtr, const istd::IChangeable::ChangeSet& changeSet) override;

	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentDestroyed() override;

private:
	I_REF(ifile::IFilePersistence, m_documentPersistenceCompPtr);
	I_REF(ifile::IFilePersistence, m_undoManagerPersistenceCompPtr);
	I_REF(ifile::IFileNameParam, m_rootFolderCompPtr);
	I_REF(ifile::IFileNameParam, m_undoManagerFilePathCompPtr);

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

	int m_uniqueFileCounter;
	UndoStepPtr m_currentStatePtr;
	/**
		Step whose file holds the document as it is now; empty if no file holds it.
	*/
	UndoStepPtr m_documentStatePtr;
	/**
		Snapshot of the document as it is now; empty if it is not known.
	*/
	mutable QByteArray m_documentData;
	/**
		Step whose file holds the state stored by StoreDocumentState(); empty if no file holds it.
	*/
	UndoStepPtr m_storedStatePtr;
	/**
		Snapshot of the state stored by StoreDocumentState(); empty if no state is stored.
	*/
	QByteArray m_storedStateData;

	bool m_isBlocked;
	bool m_isDestroying;
	bool m_isInitialized;

	QByteArray m_documentId;
	QByteArray m_documentTypeId;

	imtbase::TModelUpdateBinder<istd::IChangeable, CFileBasedUndoManagerComp> m_modelObserver;
};


} // namespace imtdoc
