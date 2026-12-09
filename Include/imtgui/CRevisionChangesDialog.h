// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtWidgets/QDialog>


class QLabel;
class QTextBrowser;


namespace imtgui
{


/**
	Window with the changes of a document: the changelog of one revision or the differences between two revisions.
	The changes are given as HTML, as imtbase::IDocumentChangeGenerator::GetOperationDescription returns them.
*/
class CRevisionChangesDialog: public QDialog
{
	Q_OBJECT

public:
	explicit CRevisionChangesDialog(QWidget* parentPtr = nullptr);

	/**
		Set the title line above the changes and the changes as HTML. An empty text shows \a emptyText instead.
	*/
	void SetChanges(const QString& title, const QString& changesHtml, const QString& emptyText);

private:
	QLabel* m_titleLabelPtr;
	QTextBrowser* m_changesViewPtr;
};


} // namespace imtgui


