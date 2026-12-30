import QtQuick 2.12
import QtTest 1.12
import imtgui 1.0
import imtcontrols 1.0

// The bounds of an own period are calendar days in every time zone.
Item {
	id: root

	width: 600
	height: 600

	TimeFilterDelegate {
		id: filterDelegate
	}

	Component {
		id: paramViewComp

		TimeFilterParamView {
		}
	}

	TestCase {
		name: "TimeFilterDelegate"
		when: windowShown

		function test_dayStaysTheSameDay_data(){
			return [
				{tag: "midnight", date: new Date(2026, 11, 24, 0, 0, 0)},
				{tag: "noon", date: new Date(2026, 11, 24, 12, 0, 0)},
				{tag: "last minute", date: new Date(2026, 11, 24, 23, 59, 0)}
			]
		}

		function test_dayStaysTheSameDay(data){
			let view = createTemporaryObject(paramViewComp, root)
			compare(view.dayToText(data.date), "2026-12-24T00:00:00.000Z")

			let day = view.dayFromText("2026-12-24T00:00:00.000Z")
			compare(day.getFullYear(), 2026)
			compare(day.getMonth(), 11)
			compare(day.getDate(), 24)
		}

		function test_chipNamesTheDays(){
			filterDelegate.setTimeRange("2026-12-23T00:00:00.000Z", "2026-12-24T00:00:00.000Z", true)
			compare(filterDelegate.mainButtonText, "23 Dec - 24 Dec")
		}

		function test_lastSevenDaysIncludeToday(){
			filterDelegate.showFilterDetails = true
			filterDelegate.setTimeUnit("For", "Week", true)

			let end = new Date()
			let begin = new Date(end)
			begin.setUTCDate(begin.getUTCDate() - 6)
			verify(filterDelegate.mainButtonText.indexOf("(" + String(begin.getUTCDate()).padStart(2, "0")) > 0, filterDelegate.mainButtonText)
			verify(filterDelegate.mainButtonText.indexOf("- " + String(end.getUTCDate()).padStart(2, "0")) > 0, filterDelegate.mainButtonText)
		}
	}
}
