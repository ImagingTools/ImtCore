// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <ilog/CMessage.h>

// ImtCore includes
#include <imtauth/IAuditMessage.h>


namespace imtauth
{


/**
	Message of the audit log: an ilog::CMessage with the log type and the context of the event.
	It is serialized as the ilog::CMessage it is, followed by its context.

	\ingroup Authentication
*/
class CAuditMessage:
			public ilog::CMessage,
			virtual public IAuditMessage
{
public:
	typedef ilog::CMessage BaseClass;

	CAuditMessage();
	CAuditMessage(
				const QByteArray& logTypeId,
				istd::IInformationProvider::InformationCategory category,
				const QByteArray& eventId,
				const QString& text,
				const QString& source,
				const QDateTime* timeStampPtr = nullptr);

	void SetLogTypeId(const QByteArray& logTypeId);
	void SetTenantId(const QByteArray& tenantId);
	void SetEventId(const QByteArray& eventId);
	void SetActorId(const QByteArray& actorId);
	void SetSubjectId(const QByteArray& subjectId);
	void SetProductId(const QByteArray& productId);
	void SetFailure(bool isFailure);
	void SetTimeStamp(const QDateTime& timeStamp);

	// reimplemented (imtauth::IAuditMessage)
	virtual QByteArray GetLogTypeId() const override;
	virtual QByteArray GetTenantId() const override;
	virtual QByteArray GetEventId() const override;
	virtual QByteArray GetActorId() const override;
	virtual QByteArray GetSubjectId() const override;
	virtual QByteArray GetProductId() const override;
	virtual bool IsFailure() const override;

	// reimplemented (iser::IObject)
	virtual QByteArray GetFactoryId() const override;

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;

	// reimplemented (istd::IChangeable)
	virtual bool CopyFrom(const istd::IChangeable& object, CompatibilityMode mode = CM_WITHOUT_REFS) override;
	virtual bool IsEqual(const istd::IChangeable& object) const override;
	virtual istd::IChangeableUniquePtr CloneMe(CompatibilityMode mode = CM_WITHOUT_REFS) const override;

	static QByteArray GetMessageTypeId();

protected:
	QByteArray m_logTypeId;
	QByteArray m_tenantId;
	QByteArray m_eventId;
	QByteArray m_actorId;
	QByteArray m_subjectId;
	QByteArray m_productId;
	bool m_isFailure;
};


} // namespace imtauth


