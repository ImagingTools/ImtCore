.pragma library

// The key and pointer events of the page, before any item gets them: what an event filter of the application is in C++
function watch(moved){
	window.addEventListener("keydown", function(event){
		if (event.key === "Tab"){
			moved(true)
		}
	}, true)

	window.addEventListener("pointerdown", function(){
		moved(false)
	}, true)
}
