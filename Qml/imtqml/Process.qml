import QtQuick 2.12

/*
	imtqml::CQmlProcess for an application without the C++ of ImtCore: a process cannot be started.
*/
QtObject {
	id: root

	property int exitCode: 0
	property int exitStatus: 0
	property int state: 0

	signal started()
	signal finished()
	signal error()
	signal standardError(string error)
	signal standardOutput(string error)

	function start(command, processArguments){
		Qt.callLater(root.__fail)
	}

	function addArgument(argument){
	}

	function kill(){
	}

	function terminate(){
	}

	function setEnviroment(enviroments){
	}

	function __fail(){
		root.exitCode = -1
		root.exitStatus = 1
		root.error()
		root.finished()
	}
}
