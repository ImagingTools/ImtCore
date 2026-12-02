// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QHash>
#include <QtCore/QMutex>

// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtauth/IServerEnrollmentStore.h>


namespace imtauth
{


/**
	Enrollments of the servers of products kept in a JSON file.
	A relative \c FilePath is taken in the application data directory.
*/
class CServerEnrollmentStoreComp:
			public ilog::CLoggerComponentBase,
			virtual public IServerEnrollmentStore
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CServerEnrollmentStoreComp);
		I_REGISTER_INTERFACE(IServerEnrollmentStore);
		I_ASSIGN(m_filePathAttrPtr, "FilePath", "File the enrollments are kept in, relative to the application data directory", true, "ServerEnrollments.json");
	I_END_COMPONENT;

	// reimplemented (imtauth::IServerEnrollmentStore)
	virtual bool GetEnrollment(const QByteArray& clientProductId, Enrollment& enrollment) const override;
	virtual bool SetEnrollment(const Enrollment& enrollment) override;
	virtual bool SetEnrollmentStatus(const QByteArray& clientProductId, EnrollmentStatus status) override;

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;

private:
	QString GetFilePath() const;
	void Load();
	bool Save() const;

private:
	I_ATTR(QString, m_filePathAttrPtr);

	mutable QMutex m_mutex;
	QHash<QByteArray, Enrollment> m_enrollments;
};


} // namespace imtauth


