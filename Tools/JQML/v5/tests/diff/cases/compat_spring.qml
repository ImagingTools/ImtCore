import QtQuick

Item {
    id: root
    SpringAnimation {
        id: spring
        target: root
        property: "x"
        to: 42
    }
    Component.onCompleted: {
        console.log("defaults", spring.spring, spring.damping, spring.velocity, spring.mass, spring.epsilon, spring.modulus)
        spring.spring = 3
        spring.damping = 0.3
        spring.start()
        console.log("running", spring.running, root.x)
        spring.complete()
        console.log("completed", spring.running, root.x)
        Qt.quit()
    }
}
