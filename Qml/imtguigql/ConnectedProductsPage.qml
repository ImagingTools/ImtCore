// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import imtauthgui 1.0
import imtdocgui 1.0
import imtguigql 1.0

/**
 * The page of the connected products with its GraphQL services.
 * An application where they are installed products shows their installation data and projects.
 */
Item {
	id: page

	anchors.fill: parent

	property bool showInstallation: false
	property bool showCredentials: true
	property bool showAdministration: true
	property string projectsCommandId: ""
	property string projectsTitleField: "name"
	property string collectionTitle: qsTr("Products")

	GqlBasedCollectionDocumentService {
		id: gqlDocumentService
		collectionId: "ConnectedProducts"
	}

	MultiDocumentCollectionView {
		anchors.fill: parent
		documentManager: gqlDocumentService
		historyPath: "ConnectedProducts"
		contentColor: Style.baseColor
		pageIcon: "Icons/Product"

		Component.onCompleted: {
			setCollectionViewComp(page.collectionTitle, productListComp)
		}
	}

	Component.onCompleted: {
		gqlDocumentService.registerDocumentViewData("ConnectedProduct", "Editor", productEditorComp, productControllerComp)
	}

	Component {
		id: productEditorComp

		ConnectedProductView {
			tokenApiClient: gqlTokenApiClient
			showInstallation: page.showInstallation
			showCredentials: page.showCredentials
			showAdministration: page.showAdministration
			projectsCommandId: page.projectsCommandId
			projectsTitleField: page.projectsTitleField
			commandsControllerComp: Component {
				GqlBasedCommandsController {
					typeId: "ConnectedProduct"
				}
			}

			// Each opened product has its own services: their models and signals belong to one product
			GqlBasedServerTokenApiClient {
				id: gqlTokenApiClient
			}
		}
	}

	Component {
		id: productControllerComp

		ConnectedProductDocumentController {
			documentManager: gqlDocumentService
		}
	}

	Component {
		id: productListComp

		ConnectedProductCollectionView {
			documentManager: gqlDocumentService
			contentColor: Style.baseColor
		}
	}
}
