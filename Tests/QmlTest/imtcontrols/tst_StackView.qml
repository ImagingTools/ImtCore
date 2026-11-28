import QtQuick 2.12
import QtTest 1.12
import "../../../Qml/imtcontrols/Views" as Controls

Item {
    width: 300
    height: 200

    Component {
        id: stackComponent

        Controls.StackView {
            width: 300
            height: 200
        }
    }

    Component {
        id: mainPage

        Item {
            objectName: "dashboard"
            property int visits: 0
        }
    }

    Component {
        id: childPage

        Item {
            objectName: "analytics"
            property int visits: 0
        }
    }

    TestCase {
        id: testCase

        name: "StackView"
        when: windowShown

        function test_loadsSelectedPageOnce(){
            let stack = createTemporaryObject(stackComponent, testCase.parent, {loadPagesOnDemand: true})
            let added = []
            let selected = []
            stack.pageAdded.connect(function(index, item){ added.push(item.objectName) })
            stack.currentPageChanged.connect(function(item){
                if (item){
                    selected.push(item.objectName)
                }
            })
            stack.addPage(mainPage)
            stack.addPage(childPage)
            compare(stack.count, 2)
            compare(added, ["dashboard"])
            let dashboard = stack.currentPage()
            compare(dashboard.objectName, "dashboard")
            stack.setCurrentIndex(1)
            let analytics = stack.currentPage()
            compare(analytics.objectName, "analytics")
            compare(added, ["dashboard", "analytics"])
            analytics.visits = 3
            stack.setCurrentIndex(0)
            verify(stack.currentPage() === dashboard)
            stack.setCurrentIndex(1)
            verify(stack.currentPage() === analytics)
            compare(stack.currentPage().visits, 3)
            compare(selected, ["dashboard", "analytics", "dashboard", "analytics"])
            compare(added.length, 2)
        }

        function test_eagerIsDefault(){
            let stack = createTemporaryObject(stackComponent, testCase.parent)
            let added = []
            stack.pageAdded.connect(function(index, item){ added.push(item.objectName) })
            stack.addPage(mainPage)
            stack.addPage(childPage)
            compare(added, ["dashboard", "analytics"])
            compare(stack.currentIndex, 0)
        }
    }
}
