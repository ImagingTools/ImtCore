// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// Qt includes
#include <QtTest/QtTest>

// ACF includes
#include <icomp/TSimComponentWrap.h>

// ImtCore includes
#include <imtauth/CAuditMessage.h>
#include <imtauthdb/CAuditMessageDbDelegateComp.h>
#include <imtbase/CObjectCollection.h>


/**
	The audit log is append-only: its delegate inserts a message and makes no query that changes or removes one. The
	queries are checked as text, no database is needed.
*/
class CAuditMessageDbDelegateTest: public QObject
{
	Q_OBJECT

private slots:
	void init();
	void cleanup();

	void InsertIsMadeTest();
	void UpdateIsNotMadeTest();
	void RemovalIsNotMadeTest();
	void ResetIsNotMadeTest();
	void RenameAndDescriptionAreNotMadeTest();
	void TextSearchKeepsSemicolonTest();
	void UnreadableDataIsReadFromColumnsTest();

private:
	using DelegateComp = icomp::TSimComponentWrap<imtauthdb::CAuditMessageDbDelegateComp>;

	std::unique_ptr<DelegateComp> m_delegatePtr;
	imtbase::CObjectCollection m_collection;
	std::unique_ptr<imtauth::CAuditMessage> m_messagePtr;
};


