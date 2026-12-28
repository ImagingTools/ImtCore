// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>
#include <QtCore/QDateTime>
#include <QtCore/QList>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtauth
{


/**
	Who of the asking organization sees the documents shared with it under a contract, as it decided for the contract.
*/
struct ContractShareDistribution
{
	QByteArray contractId;
	/// A value of IDocumentShareInfo::DistributionMode except DDM_CONTRACT_DEFAULT
	int distributionMode = 1;
	QByteArrayList groupIds;
};


/**
	A contract named as its parties see it.
*/
struct ContractTitle
{
	QByteArray contractId;
	QString number;
	QString name;
};


/**
	An organization linked to another one by a concluded contract.
*/
struct RelatedTenantInfo
{
	QByteArray tenantId;
	QString tenantName;
	// False: the asking user may not learn of the organization and gives it nothing, only the documents are checked by its ID
	bool isKnown = true;
	// A link of the two is in force now; a contract that comes into force later or a link out of its period gives nothing
	bool isEffective = true;
	// The concluded contracts linking the two that did not end
	QByteArrayList relatedContractIds;
	// The contracts whose link of the two is in force and allows to share documents, followed by the contracts they replaced:
	// the documents shared under a replaced contract stay shared under the new one
	QByteArrayList sharingContractIds;
	// The contracts documents can be shared under now: the ones of sharingContractIds whose link allows it, without the replaced ones
	QList<ContractTitle> sharingContracts;
	// The decisions of the asking organization for the sharing contracts it decided for; a replaced contract follows its successor
	QList<ContractShareDistribution> sharingDistributions;
	// Start of the uninterrupted period of links of the two; invalid when unknown
	QDateTime relatedSince;
};


/**
	One link of two tenants in a contract: the end is invalid while it holds.
*/
struct RelationshipPeriod
{
	QDateTime start;
	QDateTime end;
};


/**
	Start of the uninterrupted period covered by the relationships, starting from the active ones and going back over every earlier one that lasted until a later one started.
	Invalid when there is no active relationship or the start of an active one is unknown.
*/
inline QDateTime GetUninterruptedStart(const QList<RelationshipPeriod>& periods)
{
	QDateTime retVal;
	for (const RelationshipPeriod& period : periods){
		if (period.end.isValid()){
			continue;
		}

		if (!period.start.isValid()){
			return QDateTime();
		}

		if (!retVal.isValid() || period.start < retVal){
			retVal = period.start;
		}
	}

	bool isExtended = retVal.isValid();
	while (isExtended){
		isExtended = false;
		for (const RelationshipPeriod& period : periods){
			if (period.end.isValid() && period.start.isValid() && period.start < retVal && period.end >= retVal){
				retVal = period.start;
				isExtended = true;
			}
		}
	}

	return retVal;
}


/**
	Start time of a relationship as the providers report it.
*/
inline QDateTime ParseRelationshipTime(const QString& time)
{
	QDateTime retVal = QDateTime::fromString(time, Qt::ISODateWithMs);
	if (!retVal.isValid()){
		retVal = QDateTime::fromString(time, Qt::ISODate);
	}
	if (retVal.isValid() && retVal.timeSpec() == Qt::LocalTime){
		retVal.setTimeSpec(Qt::UTC);
	}

	return retVal;
}


typedef QList<RelatedTenantInfo> RelatedTenantInfos;


/**
	A contract with people of an organization in force: the users it binds give the organization their personal
	documents under it. The list of its users is not here, it can be long: its revision tells when it changed.
*/
struct AudienceSharingContract
{
	ContractTitle title;
	bool isAcceptanceRequired = false;
	/// Grows with every change of the list and every answer of its users (IContractAudience::GetAudienceRevisions)
	qint64 audienceRevision = 0;
	/// The decision of the organization about the documents it gets under the contract; the contract ID is empty without one
	ContractShareDistribution distribution;
};

typedef QList<AudienceSharingContract> AudienceSharingContracts;


/**
	The organizations related to an organization: linked to it by a concluded contract that did not end yet.
	\ingroup Tenant
*/
class ITenantRelationshipProvider: virtual public istd::IPolymorphic
{
public:
	/**
		Get the tenants linked to \a tenantId by a concluded contract; \c isEffective tells whether a link is in force now.
		\param tenantNamePtr Receives the name of \a tenantId itself, if known.
		\param isReadPtr Receives false if the relationships could not be read, e.g. for lack of permissions.
	*/
	virtual RelatedTenantInfos GetRelatedTenants(const QByteArray& tenantId, const QByteArray& productId, QString* tenantNamePtr = nullptr, bool* isReadPtr = nullptr) const = 0;

	/**
		Get the contracts with people of the organization in force, in the product: its users give it their personal documents under them.
	*/
	virtual AudienceSharingContracts GetAudienceSharingContracts(const QByteArray& tenantId, const QByteArray& productId, bool* isReadPtr = nullptr) const = 0;

	/**
		Get the organizations the user may give its personal documents, each with the contracts with people in force that
		bind the user now (\c sharingContractIds and \c sharingContracts).
		\param contractId Only this contract, when given.
	*/
	virtual RelatedTenantInfos GetPersonalShareTargets(
				const QByteArray& userId,
				const QByteArray& productId,
				const QByteArray& contractId = QByteArray(),
				bool* isReadPtr = nullptr) const = 0;

	/**
		Get the users of \c userIds the contract with people of the organization binds now: listed, and accepted, or need
		not answer and did not refuse. None if the contract is not in force or of another product.
		\return false if it could not be read.
	*/
	virtual bool FilterBoundAudience(
				const QByteArray& tenantId,
				const QByteArray& productId,
				const QByteArray& contractId,
				const QByteArrayList& userIds,
				QByteArrayList& boundUserIds) const = 0;
};


} // namespace imtauth


