// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QDateTime>

// ACF includes
#include <iser/IObject.h>
#include <istd/TSmartPtr.h>


namespace imtauth
{


/**
	The answer of a user of a group party to an internal contract: the user accepted its terms or declined them.
	A user without an answer has not answered yet.
	\ingroup Tenant
*/
class IContractMemberAcceptance: virtual public iser::IObject
{
public:
	virtual QByteArray GetContractId() const = 0;
	virtual void SetContractId(const QByteArray& value) = 0;

	virtual QByteArray GetUserId() const = 0;
	virtual void SetUserId(const QByteArray& value) = 0;

	virtual bool IsAccepted() const = 0;
	virtual void SetAccepted(bool value) = 0;

	/**
		The revision and the hash of the terms the user answered to
	*/
	virtual int GetRevision() const = 0;
	virtual void SetRevision(int value) = 0;
	virtual QByteArray GetContentHash() const = 0;
	virtual void SetContentHash(const QByteArray& value) = 0;

	virtual QString GetComment() const = 0;
	virtual void SetComment(const QString& value) = 0;

	virtual QDateTime GetAnsweredAt() const = 0;
	virtual void SetAnsweredAt(const QDateTime& value) = 0;
};


typedef istd::TUniqueInterfacePtr<IContractMemberAcceptance> IContractMemberAcceptanceUniquePtr;
typedef istd::TSharedInterfacePtr<IContractMemberAcceptance> IContractMemberAcceptanceSharedPtr;
typedef QList<IContractMemberAcceptanceSharedPtr> ContractMemberAcceptanceList;


} // namespace imtauth


