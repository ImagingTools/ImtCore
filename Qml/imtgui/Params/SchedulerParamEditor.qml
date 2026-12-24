import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtbaseImtBaseTypesSdl 1.0

ParamEditorBase {
	id: schedulerParamEditor
	
	property SchedulerParam schedulerParam: editorModel
	editorModelComp: Component {
		SchedulerParam {}
	}

	sourceComp: Component {
		Item {
			id: root;
		
			width: schedulerParamEditor.width;
			height: column.height;

			Column {
				id: column;
				width: root.width;
				spacing: Style.marginM;
		
				GroupElementView {
					id: group;
					width: parent.width;
		
					ElementView {
						id: timePicker;
						name: qsTr("Start Time")
						enabled: group.schedulerInterval > 0
						controlComp: Component {
							TimeInput {
								property string schedulerStartTime: schedulerParamEditor.schedulerParam ? schedulerParamEditor.schedulerParam.m_startTime : ""
								
								hasTitle: false
								// The time of the schedule, not the current one
								canShowCurrentTime: false
								
								onSchedulerStartTimeChanged: {
									if (schedulerStartTime != ""){
										let parts = schedulerStartTime.split(" ")
										if (parts.length == 2){
											let time = parts[1]
											setTime(time)
										}
									}
								}
								
								onTimeChanged: {
									if (!schedulerParamEditor.schedulerParam){
										return
									}
									
									// The date of the start time is kept: a date in the future postpones the schedule
									let parts = schedulerParamEditor.schedulerParam.m_startTime.split(" ")
									let date = (parts.length == 2 && parts[0] !== "") ? parts[0] : "01-01-2000"
									let startTime = date + " " + value
									if (schedulerParamEditor.schedulerParam.m_startTime !== startTime){
										schedulerParamEditor.schedulerParam.m_startTime = startTime
									}
								}
							}
						}
					}
					
					readonly property var intervals: [0, 86400, 604800, 2592000]
					readonly property int schedulerInterval: schedulerParamEditor.schedulerParam ? schedulerParamEditor.schedulerParam.m_interval : -1

					onSchedulerIntervalChanged: updateIntervalSelection()
					Component.onCompleted: updateIntervalSelection()

					function updateIntervalSelection(){
						comboBox.currentIndex = intervals.indexOf(schedulerInterval)
					}

					ComboBoxElementView {
						id: comboBox
						name: qsTr("Backup Interval")
						model: comboBoxModel
						changeable: schedulerParamEditor.schedulerParam !== null

						onCurrentIndexChanged: {
							let index = comboBox.currentIndex
							if (schedulerParamEditor.schedulerParam && index >= 0 && index < group.intervals.length && group.schedulerInterval !== group.intervals[index]){
								// An interval needs a start time: the one shown, 00:00
								if (group.intervals[index] > 0 && schedulerParamEditor.schedulerParam.m_startTime === ""){
									schedulerParamEditor.schedulerParam.m_startTime = "01-01-2000 00:00"
								}

								schedulerParamEditor.schedulerParam.m_interval = group.intervals[index]
							}
						}
					}
				}

				TreeItemModel{
					id: comboBoxModel;
		
					Component.onCompleted: {
						let index = comboBoxModel.insertNewItem();
						comboBoxModel.setData("id", "Off", index)
						comboBoxModel.setData("name", qsTr("Off"), index)

						index = comboBoxModel.insertNewItem();
						comboBoxModel.setData("id", "Day", index)
						comboBoxModel.setData("name", qsTr("Day"), index)
		
						index = comboBoxModel.insertNewItem();
						comboBoxModel.setData("id", "Week", index)
						comboBoxModel.setData("name", qsTr("Week"), index)
		
						index = comboBoxModel.insertNewItem();
						comboBoxModel.setData("id", "Month", index)
						comboBoxModel.setData("name", qsTr("Month"), index)
					}
				}
			}
		}
	}
}

