// What the runtime waits for outside of its own queues, for window.qmlTest (QmlTest/TestApi.js: whenIdle):
// loading: a token per picture that is being read and per XMLHttpRequest in flight (QmlTest/TestApi.js adds them);
// frames: the steps of a movement (Flickable, PathView, TableView, Tumbler) that wait for their animation frame.
module.exports = { loading: new Set(), frames: 0 }
