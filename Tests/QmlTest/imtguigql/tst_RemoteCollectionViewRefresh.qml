import QtQuick 2.12
import QtTest 1.12
import imtauthgui 1.0
import imtguigql 1.0

TestCase {
	id: testCase
	name: "RemoteCollectionViewRefresh"
	when: windowShown

	Component {
		id: viewComp

		RemoteCollectionView {
			id: view
			visible: false
			tableViewParamsStoredServer: false
			property int refreshCount: 0

			function doUpdateGui(){
				view.refreshCount++
			}
		}
	}

	function cleanup(){
		AuthorizationController.__tenantSwitchInProgress = false
	}

	function test_notificationsCoalesce(){
		let view = createTemporaryObject(viewComp, testCase)
		verify(view)
		view.refreshCount = 0
		view.handleSubscription(null, null)
		view.handleSubscription(null, null)
		compare(view.refreshCount, 0)
		tryCompare(view, "refreshCount", 1)
	}

	// A refreshed list is up to date: the notice about remote changes goes with the refresh
	function test_refreshClearsRemoteChangesNotice(){
		let view = createTemporaryObject(viewComp, testCase)
		verify(view)
		view.refreshCount = 0
		view.handleSubscription(null, {"valid": true, "isRemoteChange": true, "isLocalChange": false})
		verify(view.hasRemoteChanges)
		wait(50)
		compare(view.refreshCount, 0)
		view.handleSubscription(null, null)
		tryCompare(view, "refreshCount", 1)
		verify(!view.hasRemoteChanges)
	}

	function test_switchRefreshesWithNewSession(){
		let view = createTemporaryObject(viewComp, testCase)
		verify(view)
		view.refreshCount = 0
		view.handleSubscription(null, null)
		AuthorizationController.__tenantSwitchInProgress = true
		wait(50)
		compare(view.refreshCount, 0)
		AuthorizationController.tenantSelected("")
		AuthorizationController.__tenantSwitchInProgress = false
		wait(50)
		compare(view.refreshCount, 1)
	}

	function test_failedSwitchReplaysPendingRefresh(){
		let view = createTemporaryObject(viewComp, testCase)
		verify(view)
		view.refreshCount = 0
		AuthorizationController.__tenantSwitchInProgress = true
		view.handleSubscription(null, null)
		wait(50)
		compare(view.refreshCount, 0)
		AuthorizationController.__tenantSwitchInProgress = false
		tryCompare(view, "refreshCount", 1)
	}
}
