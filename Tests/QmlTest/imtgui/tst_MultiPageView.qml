import QtQuick 2.12
import QtTest 1.12
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtgui 1.0

TestCase {
	id: testCase

	name: "MultiPageView"
	when: windowShown

	Component {
		id: viewComp

		MultiPageView {
			width: 600
			height: 600
		}
	}

	Component {
		id: pageComp

		Item {
		}
	}

	Component {
		id: dialogViewComp

		DialogManagerView {
			anchors.fill: parent
		}
	}

	Component {
		id: requirementComp

		PageRequirement {
		}
	}

	function test_removedPageKeepsTheCurrentOne(){
		let view = createTemporaryObject(viewComp, testCase.parent)
		view.addPage("A", "A", pageComp, "")
		view.addPage("B", "B", pageComp, "")
		view.addPage("C", "C", pageComp, "")
		view.activatePage(2)

		view.removePage("A")
		compare(view.pagesModel.get(view.currentIndex).id, "C")

		view.removePage("C")
		compare(view.pagesModel.get(view.currentIndex).id, "B")
		verify(view.getPageById("B") !== null)

		view.removePage("B")
		compare(view.currentIndex, -1)
	}

	function test_availablePageIsAddedOnce(){
		let view = createTemporaryObject(viewComp, testCase.parent)
		view.addPage("A", "A", pageComp, "")
		view.activatePage(0)

		view.setPageAvailable(true, "History", "History", pageComp, "")
		view.setPageAvailable(true, "History", "History", pageComp, "")
		compare(view.pagesModel.count, 2)
		compare(view.currentIndex, 0)

		view.setPageAvailable(false, "History", "History", pageComp, "")
		view.setPageAvailable(false, "History", "History", pageComp, "")
		compare(view.pagesModel.count, 1)
		compare(view.currentIndex, 0)
	}

	function requiredMarkOf(view, pageId){
		let row = findItem(view, function(item){ return item.objectName === "Page_" + pageId })
		return findItem(row, function(item){ return item.objectName === "RequiredMark" && item.visible })
	}

	function findItem(item, check){
		if (check(item)){
			return item
		}

		for (let i = 0; i < item.children.length; ++i){
			let found = findItem(item.children[i], check)
			if (found){
				return found
			}
		}

		return null
	}

	function createView(pageCount){
		// TestCase itself is invisible, the view needs a visible parent
		let view = createTemporaryObject(viewComp, testCase.parent)
		for (let i = 0; i < pageCount; ++i){
			view.addPage("Page" + i, "Page " + i, pageComp, "")
		}
		view.currentIndex = 0
		return view
	}

	function sidebarFlickable(view){
		return findItem(view, function(item){ return item.contentHeight !== undefined && item.interactive !== undefined && item.flickableDirection !== undefined })
	}

	function test_fittingPagesDoNotScroll(){
		let view = createView(4)
		let flickable = sidebarFlickable(view)
		verify(flickable)
		wait(50)
		verify(flickable.contentHeight > 4 * 10, "the pages are laid out")
		verify(flickable.contentHeight <= flickable.height)
		verify(!flickable.interactive)
	}

	function test_aNarrowViewKeepsOnlyTheIcons(){
		let view = createView(3)
		view.addSubPage("Page1", "Sub1", "Sub 1", pageComp)
		view.addSubPage("Page1", "Sub2", "Sub 2", pageComp)
		let flickable = sidebarFlickable(view)
		verify(!view.compact)
		let wideWidth = flickable.width

		view.width = view.panelWidth + 200
		verify(view.compact, "200 px are left for the page")
		verify(flickable.width < wideWidth / 2, "the page list shrinks to the icons: " + flickable.width)

		let sub1 = findItem(view, function(item){ return item.objectName === "Page_Sub1" })
		let sub2 = findItem(view, function(item){ return item.objectName === "Page_Sub2" })
		verify(!sub1.visible, "subpages of a collapsed parent are hidden")

		let parentPage = findItem(view, function(item){ return item.objectName === "Page_Page1" })
		// The column lays the rows out again on the next polish
		waitForRendering(view)
		mouseClick(parentPage)
		compare(view.currentIndex, view.getIndexById("Sub1"), "the parent opens its subpage")
		verify(sub1.visible && sub2.visible, "every subpage stays reachable in the compact mode")

		waitForRendering(view)
		mouseClick(sub2)
		compare(view.currentIndex, view.getIndexById("Sub2"))

		mouseClick(parentPage)
		verify(!sub2.visible)
		verify(parentPage.__isSelected, "the collapsed parent shows the selection of its subpage")

		view.width = 600
		verify(!view.compact)
		compare(flickable.width, wideWidth)
	}

	function test_aPageWithAnEmptyRequiredFieldIsMarkedBeforeItIsOpened(){
		let view = createView(3)
		let requirement = createTemporaryObject(requirementComp, testCase, {"pageView": view, "pageId": "Page2", "name": "Name", "isMissing": true})
		compare(view.pagesModel.get(2).loaded, false, "the page is not loaded")
		compare(view.pagesModel.get(2).missingFields, "Name")
		verify(requiredMarkOf(view, "Page2"), "the page is marked")
		verify(!requiredMarkOf(view, "Page1"), "other pages are not")

		let other = createTemporaryObject(requirementComp, testCase, {"pageView": view, "pageId": "Page2", "name": "E-mail", "isMissing": true})
		compare(view.pagesModel.get(2).missingFields, "Name, E-mail")

		requirement.isMissing = false
		compare(view.pagesModel.get(2).missingFields, "E-mail")
		other.destroy()
		tryCompare(view.pagesModel.get(2), "missingFields", "")
		verify(!requiredMarkOf(view, "Page2"), "a filled page loses the mark")
	}

	// The tooltip of the mark goes with the mark, although the pointer has not moved
	function test_theTooltipGoesWithTheMark(){
		ModalDialogManager.activeView = createTemporaryObject(dialogViewComp, testCase.parent)
		let view = createTemporaryObject(viewComp, testCase.parent)
		view.addPage("Page0", "Page 0", pageComp, "")
		let requirement = createTemporaryObject(requirementComp, testCase, {"pageView": view, "pageId": "Page0", "name": "Name", "isMissing": true})
		let row = findItem(view, function(item){ return item.objectName === "Page_Page0" })
		waitForRendering(view)
		mouseMove(row, 20, 10)
		tryVerify(function(){ return ModalDialogManager.count === 1 }, 3000, "the mark is explained")

		requirement.isMissing = false
		tryVerify(function(){ return ModalDialogManager.count === 0 }, 3000, "nothing is missing any more")

		requirement.isMissing = true
		tryVerify(function(){ return ModalDialogManager.count === 1 }, 3000)
		view.clear()
		tryVerify(function(){ return ModalDialogManager.count === 0 }, 3000, "the page is gone")
	}

	function test_aRequirementDeclaredBeforeItsPageMarksItWhenItIsAdded(){
		let view = createTemporaryObject(viewComp, testCase.parent)
		createTemporaryObject(requirementComp, testCase, {"pageView": view, "pageId": "Late", "name": "Name", "isMissing": true})
		view.addPage("Late", "Late", pageComp, "")
		compare(view.pagesModel.get(0).missingFields, "Name")

		view.clear()
		view.addPage("Late", "Late", pageComp, "")
		compare(view.pagesModel.get(0).missingFields, "Name", "the pages built again are marked again")
	}

	function test_aCollapsedParentShowsTheMarksOfItsSubpages(){
		let view = createView(2)
		view.addSubPage("Page1", "Sub1", "Sub 1", pageComp)
		createTemporaryObject(requirementComp, testCase, {"pageView": view, "pageId": "Sub1", "name": "Name", "isMissing": true})
		compare(view.pagesModel.get(view.getIndexById("Page1")).missingFields, "Name")
		verify(requiredMarkOf(view, "Page1"), "the collapsed parent is marked")

		view.toggleExpanded("Page1")
		verify(!requiredMarkOf(view, "Page1"), "the expanded parent leaves the mark to its subpage")
		verify(requiredMarkOf(view, "Sub1"))

		view.width = view.panelWidth + 200
		verify(view.compact)
		verify(requiredMarkOf(view, "Sub1"), "the compact mode keeps the mark")
	}

	function test_pagesThatDoNotFitScrollToTheLast(){
		let view = createView(30)
		let flickable = sidebarFlickable(view)
		// The column lays the pages out on the next polish
		tryVerify(function(){ return flickable.contentHeight > flickable.height }, 2000, "30 pages do not fit 600 px")
		verify(flickable.interactive)

		let last = findItem(view, function(item){ return item.objectName === "Page_Page29" })
		verify(last)
		flickable.contentY = flickable.contentHeight - flickable.height
		wait(50)
		let bottom = last.mapToItem(flickable, 0, last.height).y
		verify(bottom <= flickable.height + 1, "the last page is reachable: " + bottom + " of " + flickable.height)

		mouseClick(last)
		compare(view.currentIndex, 29)
	}
}
