// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtgui/CObjectCollectionRevisionDialog.h>


// Qt includes
#include <QtWidgets/QApplication>
#include <QtWidgets/QMenu>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPushButton>

// ImtCore includes
#include <imtbase/CObjectCollection.h>
#include <imtbase/COperationChanges.h>
#include <imtgui/CRevisionChangesDialog.h>


namespace imtgui
{


CObjectCollectionRevisionDialog::CObjectCollectionRevisionDialog(QWidget *parent)
	:QDialog(parent, Qt::WindowTitleHint)
{
	setupUi(this);
	Table->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(Table, &QTableWidget::customContextMenuRequested, this, &CObjectCollectionRevisionDialog::OnCustomContextMenuRequested);
	connect(Table, &QTableWidget::itemSelectionChanged, this, &CObjectCollectionRevisionDialog::OnSelectionChanged);

	m_compareButtonPtr = ButtonBox->addButton(tr("Compare"), QDialogButtonBox::ActionRole);
	m_compareButtonPtr->setToolTip(tr("Show the changes between the two selected revisions"));
	m_compareButtonPtr->setVisible(false);
	connect(m_compareButtonPtr, &QPushButton::clicked, this, &CObjectCollectionRevisionDialog::OnCompare);
}


void CObjectCollectionRevisionDialog::SetParams(
			const imtbase::IRevisionController::RevisionInfoList& revisions,
			int currentRevision,
			const imtbase::IObjectCollection* collectionPtr, 
			const imtbase::IRevisionController* revisionControllerPtr,
			const QByteArray& objectId,
			const QString& fileName,
			const QString& filter)
{
	ButtonBox->button(QDialogButtonBox::Ok)->setText(tr("Restore"));

	m_currentRevision = currentRevision;

	for (int i = 0; i < revisions.count(); i++){
		m_revisions[int(revisions[i].revision)] = revisions[i];

		Table->insertRow(i);

		Table->setItem(i, 0, new QTableWidgetItem(QString::number(revisions[i].revision)));
		Table->setItem(i, 1, new QTableWidgetItem(revisions[i].timestamp.toString("dd.MM.yyyy hh:mm:ss")));
		Table->setItem(i, 2, new QTableWidgetItem(revisions[i].user));
		Table->setItem(i, 3, new QTableWidgetItem(revisions[i].softwareVersion));
		Table->setItem(i, 4, new QTableWidgetItem(revisions[i].comment));

		if (revisions[i].revision == currentRevision){
			QFont font = Table->item(i, 0)->font();
			font.setBold(true);
			Table->item(i, 0)->setFont(font);
			Table->item(i, 1)->setFont(font);
			Table->item(i, 2)->setFont(font);
			Table->item(i, 3)->setFont(font);
			Table->item(i, 4)->setFont(font);
		}

		// Inactive database revisions are still stored and can be exported; only revisions without data are excluded.
		if (!revisions[i].isDataAvailable){
			m_unavailableRevisions.insert(revisions[i].revision);
			Table->item(i, 0)->setForeground(Qt::red);
			Table->item(i, 1)->setForeground(Qt::red);
			Table->item(i, 2)->setForeground(Qt::red);
			Table->item(i, 3)->setForeground(Qt::red);
			Table->item(i, 4)->setForeground(Qt::red);
			Table->item(i, 0)->setToolTip(tr("Revision package not found"));
			Table->item(i, 1)->setToolTip(tr("Revision package not found"));
			Table->item(i, 2)->setToolTip(tr("Revision package not found"));
			Table->item(i, 3)->setToolTip(tr("Revision package not found"));
			Table->item(i, 4)->setToolTip(tr("Revision package not found"));
		}

		Table->horizontalHeader()->resizeSections(QHeaderView::ResizeToContents);
	}

	m_collectionPtr = collectionPtr;
	m_revisionControllerPtr = revisionControllerPtr;
	m_objectId = objectId;
	m_fileName = fileName;
	m_filter = filter;

	OnSelectionChanged();
}


void CObjectCollectionRevisionDialog::SetDocumentChangeGenerator(imtbase::IDocumentChangeGenerator* documentChangeGeneratorPtr)
{
	m_documentChangeGeneratorPtr = documentChangeGeneratorPtr;

	OnSelectionChanged();
}


int CObjectCollectionRevisionDialog::GetSelectedRevision()
{
	const QList<int> selectedRevisions = GetSelectedRevisions();

	return (selectedRevisions.count() == 1) ? selectedRevisions.first() : -1;
}


QList<int> CObjectCollectionRevisionDialog::GetSelectedRevisions() const
{
	QList<int> retVal;

	const QModelIndexList selectedRows = Table->selectionModel()->selectedRows();
	for (const QModelIndex& index : selectedRows){
		retVal.append(Table->item(index.row(), 0)->text().toInt());
	}

	return retVal;
}


// private slots

void CObjectCollectionRevisionDialog::OnCustomContextMenuRequested(const QPoint &point)
{
	const QList<int> selectedRevisions = GetSelectedRevisions();
	if (selectedRevisions.isEmpty()){
		return;
	}

	QMenu menu(Table);

	if (selectedRevisions.count() == 1){
		const int revision = selectedRevisions.first();
		if (IsRevisionAvailable(revision)){
			QAction* actionExport = menu.addAction(QIcon(":/Icons/Export"), tr("Export"));
			connect(actionExport, &QAction::triggered, this, &CObjectCollectionRevisionDialog::OnExport);
		}

		if (m_documentChangeGeneratorPtr != nullptr){
			QAction* actionChanges = menu.addAction(tr("Changes of this revision"));
			connect(actionChanges, &QAction::triggered, this, &CObjectCollectionRevisionDialog::OnShowChanges);

			if ((revision != m_currentRevision) && IsRevisionAvailable(revision) && IsRevisionAvailable(m_currentRevision)){
				QAction* actionCompare = menu.addAction(tr("Compare with current revision"));
				connect(actionCompare, &QAction::triggered, this, &CObjectCollectionRevisionDialog::OnCompareWithCurrent);
			}
		}
	}
	else if ((selectedRevisions.count() == 2) && m_compareButtonPtr->isEnabled()){
		QAction* actionCompare = menu.addAction(tr("Compare"));
		connect(actionCompare, &QAction::triggered, this, &CObjectCollectionRevisionDialog::OnCompare);
	}

	if (!menu.isEmpty()){
		menu.exec(Table->viewport()->mapToGlobal(point));
	}
}


void CObjectCollectionRevisionDialog::OnExport()
{
	if (m_revisionControllerPtr != nullptr){
		int revision = -1;

		revision = GetSelectedRevision();
		if (revision != -1){
			QString filePath = QFileDialog::getSaveFileName(
						this,
						tr("Export File"),
						QStringLiteral("%1 (revision %2)").arg(m_fileName, QString::number(revision)),
						m_filter);

			if (!filePath.isEmpty()){
				if (!m_revisionControllerPtr->ExportRevision(*m_collectionPtr, m_objectId, revision, filePath)){
					QMessageBox::critical(this, tr("Collection"), tr("Document could not be exported"));
				}
			}
		}
	}
}


void CObjectCollectionRevisionDialog::OnSelectionChanged()
{
	const QList<int> selectedRevisions = GetSelectedRevisions();

	// Restoring needs exactly one revision.
	QPushButton* restoreButtonPtr = ButtonBox->button(QDialogButtonBox::Ok);
	if (restoreButtonPtr != nullptr){
		restoreButtonPtr->setEnabled(selectedRevisions.count() == 1);
	}

	m_compareButtonPtr->setVisible(m_documentChangeGeneratorPtr != nullptr);
	m_compareButtonPtr->setEnabled(
				(selectedRevisions.count() == 2) &&
				IsRevisionAvailable(selectedRevisions[0]) &&
				IsRevisionAvailable(selectedRevisions[1]));
}


void CObjectCollectionRevisionDialog::OnShowChanges()
{
	const int revision = GetSelectedRevision();
	if ((revision == -1) || (m_documentChangeGeneratorPtr == nullptr)){
		return;
	}

	QString changesHtml;
	const imtbase::IRevisionController::RevisionInfo revisionInfo = m_revisions.value(revision);
	imtbase::CObjectCollection changes;
	if (imtbase::COperationChanges::FromJson(revisionInfo.changes, changes)){
		changesHtml = m_documentChangeGeneratorPtr->GetOperationDescription(changes);
	}

	QString title = tr("Changes of %1 in revision %2").arg(m_fileName, QString::number(revision));
	if (!revisionInfo.user.isEmpty()){
		title += tr(", saved by %1 on %2").arg(revisionInfo.user, revisionInfo.timestamp.toString("dd.MM.yyyy hh:mm:ss"));
	}

	CRevisionChangesDialog dialog(this);
	dialog.SetChanges(title, changesHtml, tr("No changelog is stored for this revision. Compare it with another revision to see the differences."));
	dialog.exec();
}


void CObjectCollectionRevisionDialog::OnCompareWithCurrent()
{
	const int revision = GetSelectedRevision();
	if ((revision != -1) && (m_currentRevision != -1)){
		CompareRevisions(revision, m_currentRevision);
	}
}


void CObjectCollectionRevisionDialog::OnCompare()
{
	const QList<int> selectedRevisions = GetSelectedRevisions();
	if (selectedRevisions.count() == 2){
		CompareRevisions(selectedRevisions[0], selectedRevisions[1]);
	}
}


// private methods

void CObjectCollectionRevisionDialog::CompareRevisions(int revision1, int revision2)
{
	if (m_documentChangeGeneratorPtr == nullptr){
		return;
	}

	const int oldRevision = qMin(revision1, revision2);
	const int newRevision = qMax(revision1, revision2);

	QApplication::setOverrideCursor(Qt::WaitCursor);

	istd::IChangeableSharedPtr oldDataPtr;
	istd::IChangeableSharedPtr newDataPtr;
	const bool isLoaded = LoadRevision(oldRevision, oldDataPtr) && LoadRevision(newRevision, newDataPtr);

	QString changesHtml;
	QString errorMessage;
	if (isLoaded){
		imtbase::CObjectCollection changes;
		imtbase::COperationChanges::PrepareCollection(changes);
		m_documentChangeGeneratorPtr->CompareDocumentVersions(*oldDataPtr, *newDataPtr, changes, errorMessage);
		changesHtml = m_documentChangeGeneratorPtr->GetOperationDescription(changes);
	}

	QApplication::restoreOverrideCursor();

	if (!isLoaded){
		QMessageBox::critical(this, tr("Collection"), tr("The revisions could not be loaded"));

		return;
	}

	CRevisionChangesDialog dialog(this);
	dialog.SetChanges(
				tr("Changes of %1 from revision %2 to revision %3").arg(m_fileName, QString::number(oldRevision), QString::number(newRevision)),
				changesHtml,
				errorMessage.isEmpty() ? tr("No differences") : errorMessage);
	dialog.exec();
}


bool CObjectCollectionRevisionDialog::LoadRevision(int revision, istd::IChangeableSharedPtr& dataPtr) const
{
	if ((m_collectionPtr == nullptr) || (m_revisionControllerPtr == nullptr)){
		return false;
	}

	idoc::MetaInfoPtr metaInfoPtr;
	if (m_revisionControllerPtr->GetRevisionData(*m_collectionPtr, m_objectId, revision, dataPtr, metaInfoPtr) && dataPtr.IsValid()){
		return true;
	}

	// The current revision is also the stored document.
	if (revision == m_currentRevision){
		imtbase::IObjectCollection::DataPtr currentDataPtr;
		if (m_collectionPtr->GetObjectData(m_objectId, currentDataPtr) && currentDataPtr.IsValid()){
			dataPtr = currentDataPtr;

			return true;
		}
	}

	return false;
}


bool CObjectCollectionRevisionDialog::IsRevisionAvailable(int revision) const
{
	return (revision != -1) && !m_unavailableRevisions.contains(revision);
}


} // namespace imtgui


