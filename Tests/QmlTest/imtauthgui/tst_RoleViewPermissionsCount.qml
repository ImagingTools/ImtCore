import QtQuick 2.15
import QtTest 1.15
import imtauthgui 1.0
import imtauthRolesSdl 1.0

/*
 * The counter next to "Permissions" of the role editor holds the required permissions
 * already before the page is opened.
 */
TestCase {
	id: testCase
	name: "RoleViewPermissionsCount"
	when: windowShown
	width: 900
	height: 600

	Component {
		id: roleViewComp

		RoleView {
			width: 900
			height: 600
		}
	}

	Component {
		id: roleDataComp

		RoleData {}
	}

	function createRoleData(permissionIds){
		var roleData = createTemporaryObject(roleDataComp, testCase)
		roleData.emplacePermissions()
		for (var i = 0; i < permissionIds.length; i++){
			var assignment = roleData.createPermissionsArrayElement()
			assignment.m_id = permissionIds[i]
			assignment.m_direct = true
			roleData.m_permissions.addElement(assignment)
		}
		return roleData
	}

	function groups(){
		return [{groupId: "Orders", groupName: "Orders", entries: [
			{permissionId: "View", displayName: "View", requirements: []},
			{permissionId: "Edit", displayName: "Edit", requirements: ["View", "Foreign"]},
			{permissionId: "Products", displayName: "Products", requirements: ["Edit"]}
		]}]
	}

	function test_requiredPermissionsAreCounted(){
		var view = createTemporaryObject(roleViewComp, testCase.parent)
		verify(view)
		view.model = createRoleData(["Products"])
		compare(view.permissionsCount(), 1)

		view.__receivedPermissions = groups()
		compare(view.permissionsCount(), 3)

		view.model = createRoleData(["Products", "View"])
		compare(view.permissionsCount(), 3)
	}
}
