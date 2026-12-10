// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QMap>
#include <QtWidgets/QDialog>

// ImtCore includes
#include <imtbase/IRevisionController.h>
#include <imtbase/IDocumentChangeGenerator.h>
#include <GeneratedFiles/imtgui/ui_CObjectCollectionRevisionDialog.h>


class QPushButton;


namespace imtgui
{


class CObjectCollectionRevisionDialog:
			public QDialog,
			public Ui::CObjectCollectionRevisionDialog
{
	Q_OBJECT
public:
	explicit CObjectCollectionRevisionDialog(QWidget *parent = nullptr);

	void SetParams(
				const imtbase::IRevisionController::RevisionInfoList& revisions,
				int currentRevision,
				const imtbase::IObjectCollection* collectionPtr,
				const imtbase::IRevisionController* revisionControllerPtr,
				const QByteArray& objectId,
				const QString& fileName,
				const QString& filter);
	/**
		Generator used to show the changelog of a revision and to compare revisions. Without it these commands are not offered.
	*/
	void SetDocumentChangeGenerator(imtbase::IDocumentChangeGenerator* documentChangeGeneratorPtr);

	/**
		Selected revision, -1 if none or more than one is selected.
	*/
	int GetSelectedRevision();

	/**
		Selected revisions, in the order of the table.
	*/
	QList<int> GetSelectedRevisions() const;

private Q_SLOTS:
	void OnCustomContextMenuRequested(const QPoint &point);
	void OnExport();
	void OnSelectionChanged();
	void OnShowChanges();
	void OnCompareWithCurrent();
	void OnCompare();

private:
	/**
		Show the changes between two revisions in a window. The lower revision number is the old version.
	*/
	void CompareRevisions(int revision1, int revision2);
	bool LoadRevision(int revision, istd::IChangeableSharedPtr& dataPtr) const;
	bool IsRevisionAvailable(int revision) const;

private:
	const imtbase::IObjectCollection* m_collectionPtr;
	const imtbase::IRevisionController* m_revisionControllerPtr;
	QByteArray m_objectId;
	QString m_fileName;
	QString m_filter;
	QSet<int> m_unavailableRevisions;
	QMap<int, imtbase::IRevisionController::RevisionInfo> m_revisions;
	int m_currentRevision = -1;
	imtbase::IDocumentChangeGenerator* m_documentChangeGeneratorPtr = nullptr;
	QPushButton* m_compareButtonPtr = nullptr;
};


} // namespace imtgui


