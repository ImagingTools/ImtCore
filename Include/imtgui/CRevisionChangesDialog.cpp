// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtgui/CRevisionChangesDialog.h>


// Qt includes
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QLabel>
#include <QtWidgets/QTextBrowser>
#include <QtWidgets/QVBoxLayout>


namespace imtgui
{


CRevisionChangesDialog::CRevisionChangesDialog(QWidget* parentPtr)
	:QDialog(parentPtr, Qt::Window | Qt::WindowTitleHint | Qt::WindowCloseButtonHint | Qt::WindowMaximizeButtonHint)
{
	setWindowTitle(tr("Changes"));
	resize(900, 650);

	m_titleLabelPtr = new QLabel(this);
	m_titleLabelPtr->setWordWrap(true);
	m_titleLabelPtr->setTextInteractionFlags(Qt::TextSelectableByMouse);

	m_changesViewPtr = new QTextBrowser(this);
	m_changesViewPtr->setOpenLinks(false);

	QDialogButtonBox* buttonBoxPtr = new QDialogButtonBox(QDialogButtonBox::Close, this);
	connect(buttonBoxPtr, &QDialogButtonBox::rejected, this, &QDialog::reject);

	QVBoxLayout* layoutPtr = new QVBoxLayout(this);
	layoutPtr->addWidget(m_titleLabelPtr);
	layoutPtr->addWidget(m_changesViewPtr, 1);
	layoutPtr->addWidget(buttonBoxPtr);
}


void CRevisionChangesDialog::SetChanges(const QString& title, const QString& changesHtml, const QString& emptyText)
{
	m_titleLabelPtr->setText(title);

	if (changesHtml.trimmed().isEmpty()){
		m_changesViewPtr->setPlainText(emptyText);
	}
	else{
		m_changesViewPtr->setHtml(changesHtml);
	}
}


} // namespace imtgui


