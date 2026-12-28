// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CProductPermissionCatalogComp.h>


// Qt includes
#include <QtCore/QCryptographicHash>
#include <QtCore/QDateTime>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QUuid>

// ImtCore includes
#include <imtauth/CProductPermissionSnapshot.h>
#include <imtauthgql/imtauthgql.h>
#include <imtgql/imtgql.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/ProductPermissionCatalog.h>


namespace imtauthgql
{


namespace
{


constexpr qsizetype s_maxTreeSize = 16 * 1024 * 1024;


} // namespace


// reimplemented (sdl::V1_0::imtauth::CProductPermissionCatalogGqlHandlerCompBase)

sdl::V1_0::imtauth::CPublishProductPermissionsPayload CProductPermissionCatalogComp::OnPublishProductPermissions(
			const sdl::V1_0::imtauth::CPublishProductPermissionsGqlRequest& publishRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::CPublishProductPermissionsPayload response;
	response.success = false;

	const auto arguments = publishRequest.GetRequestedArguments();
	const QByteArray productId = arguments.input.has_value() && arguments.input->productId ? QByteArray(*arguments.input->productId) : QByteArray();

	// Only the server of the product publishes its tree
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr == nullptr || productId.isEmpty() || imtgql::GetSenderServerProductId(*gqlContextPtr) != productId){
		errorMessage = QStringLiteral("The permissions of the product '%1' are published by its server only").arg(QString::fromUtf8(productId));

		return response;
	}

	QJsonObject treeObject;
	if (!arguments.input->tree || !arguments.input->tree->WriteToJsonObject(treeObject)){
		errorMessage = QStringLiteral("The permission tree is not valid");

		return response;
	}

	// Stored with the tree: a change of the templates is a new publication like a change of the tree
	if (arguments.input->roleTemplates){
		QJsonObject roleTemplatesObject;
		if (!arguments.input->roleTemplates->WriteToJsonObject(roleTemplatesObject)){
			errorMessage = QStringLiteral("The role templates are not valid");

			return response;
		}

		treeObject.insert(imtauth::CProductPermissionSnapshot::s_roleTemplatesKey, roleTemplatesObject);
	}

	const QByteArray tree = QJsonDocument(treeObject).toJson(QJsonDocument::Compact);
	if (tree.size() > s_maxTreeSize){
		errorMessage = QStringLiteral("The permission tree is too large");

		return response;
	}

	const QByteArray hash = QCryptographicHash::hash(tree, QCryptographicHash::Sha256).toHex();
	const QString version = arguments.input->productVersion ? QString(*arguments.input->productVersion) : QString();

	// One writer at a time: two publications must not create two trees of a product
	QMutexLocker publishLocker(&m_publishMutex);

	// A tree that could not be found must not be stored as a second one
	bool isRead = false;
	QByteArray snapshotId;
	imtbase::IObjectCollection::DataPtr dataPtr;
	const imtauth::CProductPermissionSnapshot* storedPtr = imtauth::GetProductPermissionSnapshot(*m_snapshotCollectionCompPtr, productId, dataPtr, &isRead, &snapshotId);
	if (!isRead){
		errorMessage = QStringLiteral("Unable to read the stored permission tree");

		return response;
	}

	imtauth::CIdentifiableProductPermissionSnapshot snapshot;
	if (storedPtr != nullptr && storedPtr->GetTreeHash() == hash && storedPtr->GetProductVersion() == version){
		response.success = true;
		response.changed = false;
		response.rootOrganizationId = m_standardRoleManagerCompPtr.IsValid() ? m_standardRoleManagerCompPtr->EnsureRootOrganization(productId) : QByteArray();

		return response;
	}

	snapshot.SetProductId(productId);
	snapshot.SetProductVersion(version);
	snapshot.SetTreeHash(hash);
	snapshot.SetTree(tree);
	snapshot.SetPublishedAt(QDateTime::currentDateTimeUtc());

	bool isStored = false;
	if (snapshotId.isEmpty()){
		snapshotId = QUuid::createUuid().toString(QUuid::WithoutBraces).toUtf8();
		snapshot.SetObjectUuid(snapshotId);
		isStored = !m_snapshotCollectionCompPtr->InsertNewObject("ProductPermissionSnapshot", QString::fromUtf8(productId), QString(), &snapshot, snapshotId).isEmpty();
		if (!isStored){
			// A concurrent publisher may have inserted the product's first snapshot.
			dataPtr.Reset();
			storedPtr = imtauth::GetProductPermissionSnapshot(*m_snapshotCollectionCompPtr, productId, dataPtr, &isRead, &snapshotId);
			if (isRead && storedPtr != nullptr){
				if (storedPtr->GetTreeHash() == hash && storedPtr->GetProductVersion() == version){
					response.success = true;
					response.changed = false;
					response.rootOrganizationId = m_standardRoleManagerCompPtr.IsValid() ? m_standardRoleManagerCompPtr->EnsureRootOrganization(productId) : QByteArray();

					return response;
				}
				snapshot.SetObjectUuid(snapshotId);
				isStored = m_snapshotCollectionCompPtr->SetObjectData(snapshotId, snapshot);
			}
		}
	}
	else{
		snapshot.SetObjectUuid(snapshotId);
		isStored = m_snapshotCollectionCompPtr->SetObjectData(snapshotId, snapshot);
	}

	if (!isStored){
		errorMessage = QStringLiteral("Unable to store the permission tree");

		return response;
	}

	SendInfoMessage(0, QStringLiteral("Product '%1' published the permission tree of version '%2'").arg(QString::fromUtf8(productId), version), "CProductPermissionCatalogComp");

	response.success = true;
	response.changed = true;
	response.rootOrganizationId = m_standardRoleManagerCompPtr.IsValid() ? m_standardRoleManagerCompPtr->EnsureRootOrganization(productId) : QByteArray();

	return response;
}


} // namespace imtauthgql
