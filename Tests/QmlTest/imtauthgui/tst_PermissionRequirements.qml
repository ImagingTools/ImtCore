import QtQuick 2.15
import QtTest 1.15
import imtauthgui 1.0

TestCase {
	id: testCase
	name: "PermissionRequirements"

	function groups(){
		return [{groupId: "Orders", groupName: "Orders", entries: [
			{permissionId: "View", displayName: "View orders", requirements: []},
			{permissionId: "Edit", displayName: "Edit orders", requirements: ["View", "Foreign", "Edit"]},
			{permissionId: "Products", displayName: "Change products", requirements: ["Edit", "View"]},
			{permissionId: "CycleA", displayName: "A", requirements: ["CycleB"]},
			{permissionId: "CycleB", displayName: "B", requirements: ["CycleA"]}
		]}]
	}

	function test_requirementsAreFollowed_data(){
		return [
			{tag: "none", ids: ["View"], required: {}},
			{tag: "transitive", ids: ["Products"], required: {"Edit": ["Change products"], "View": ["Change products", "Edit orders"]}},
			{tag: "cycle", ids: ["CycleA"], required: {"CycleB": ["A"], "CycleA": ["B"]}},
			{tag: "unknown", ids: ["Foreign"], required: {}}
		]
	}

	function test_requirementsAreFollowed(data){
		var result = PermissionRequirements.requiredBy(data.ids, groups())
		compare(Object.keys(result).sort(), Object.keys(data.required).sort())
		for (var id in data.required){
			compare(result[id].slice().sort(), data.required[id].slice().sort())
		}
	}

	function test_withoutTreeNothingIsRequired(){
		compare(Object.keys(PermissionRequirements.requiredBy(["Products"], null)).length, 0)
	}
}
