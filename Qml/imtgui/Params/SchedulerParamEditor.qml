import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtbaseImtBaseTypesSdl 1.0

ParamEditorBase {
	id: schedulerParamEditor
	
	property SchedulerParam schedulerParam: editorModel
	// Off inside a group that has a frame of its own
	property bool framed: true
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
					border.width: schedulerParamEditor.framed ? 1 : 0;
		
					ElementView {
						id: timePicker;
						name: qsTr("Start Time")
						enabled: group.schedulerInterval > 0
						controlComp: Component {
							TimeInput {
								property string schedulerStartTime: schedulerParamEditor.schedulerParam ? schedulerParamEditor.schedulerParam.m_startTime : ""
								
								hasTitle: false
								// 00:00 is a time like any other, not a missing one
								canShowCurrentTime: false
								
								onIsErrorChanged: {
									timePicker.description = isError ? qsTr("Enter a time from 00:00 to 23:59") : ""
								}
								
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
									
									schedulerParamEditor.schedulerParam.m_startTime = "01-01-2000 " + value;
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

