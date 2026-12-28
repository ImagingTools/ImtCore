// The contract of window.qmlTest (Docs/JQML/TestApi.md) as one document and one list of checks. It runs on v5 in a
// browser (web/TestApiWeb.test.js) and on v4 in node (unit/TestApiV4.test.js), so a test of an application meets the
// same API in both. run() is also evaluated in the page: it uses nothing from outside of it.
const DOCUMENT = `import QtQuick

Item {
    id: root
    objectName: "root"
    width: 400
    height: 400
    property string clicked: ""

    Rectangle {
        objectName: "panel"
        width: 200; height: 150
        Text { objectName: "title"; text: "Left"; width: 50; height: 20 }
        MouseArea { objectName: "ok"; y: 30; width: 80; height: 30; onClicked: root.clicked += "left;" }
    }
    Rectangle {
        objectName: "panel"
        x: 200; width: 200; height: 150
        Text { objectName: "title"; text: "Right"; width: 50; height: 20 }
        MouseArea { objectName: "ok"; y: 30; width: 80; height: 30; onClicked: root.clicked += "right;" }
        Item {
            objectName: "inner"
            Text { objectName: "title"; text: "Deep" }
        }
    }
    MouseArea { objectName: "disabledArea"; y: 160; width: 50; height: 30; enabled: false }
    Item { objectName: "ПользовательElementView"; x: 380; y: 280; width: 10; height: 10 }
    Item { objectName: "hidden"; visible: false; x: 5; y: 7; width: 50; height: 50 }
    MouseArea { objectName: "covered"; x: 100; y: 200; width: 60; height: 40; onClicked: root.clicked += "covered;" }
    MouseArea { objectName: "cover"; x: 100; y: 200; width: 60; height: 40 }
    TextInput {
        objectName: "edit"
        property int edits: 0
        x: 200; y: 160; width: 150; height: 24
        text: "abc"
        onTextEdited: edits++
    }
    Flickable {
        objectName: "scroller"
        y: 220; width: 90; height: 60
        contentWidth: 90; contentHeight: 600
        clip: true
        Item {
            objectName: "far"
            y: 400; width: 90; height: 30
            MouseArea { objectName: "farButton"; anchors.fill: parent; onClicked: root.clicked += "far;" }
        }
    }
    ListView {
        objectName: "list"
        x: 200; y: 220; width: 100; height: 60
        clip: true
        model: 50
        delegate: Item {
            objectName: "row" + index
            width: 100; height: 20
            MouseArea { objectName: "rowButton"; anchors.fill: parent; onClicked: root.clicked += "row" + index + ";" }
        }
    }
    Loader {
        objectName: "loader"
        active: false
        sourceComponent: Component { Text { objectName: "late"; text: "late" } }
    }
}
`

// The checks that fail, as texts; settle: what lets the application go on after a change of a property
async function run(api, settle){
    let failed = []
    let check = (name, actual, expected) => {
        let a = JSON.stringify(actual), e = JSON.stringify(expected)
        if(a !== e) failed.push(name + ': got ' + a + ', expected ' + e)
    }
    let rejects = async (name, fn, part) => {
        let message = 'no error'
        try { await fn() } catch(error) { message = String(error.message) }
        if(!message.includes(part)) failed.push(name + ': got "' + message + '", expected "' + part + '"')
    }
    let names = (selector, scope = null) => api.find(scope, selector).map(handle => handle.objectName)
    let texts = (selector, scope = null) => api.find(scope, selector).map(handle => api.get(handle.id, 'text'))
    let one = (selector, scope = null) => api.find(scope, selector)[0].id
    let clicked = () => {
        let id = one('root')
        let value = api.get(id, 'clicked')
        api.set(id, 'clicked', '')
        return value
    }
    // from the corner of the document: the viewer of v4 has a bar above it
    let origin = api.info(one('root')).box
    let round = (box) => [box.x - origin.x, box.y - origin.y, box.width, box.height].map(Math.round)

    // ---- search ----
    let [left, right] = api.find(null, 'panel').map(handle => handle.id)
    check('the order of the tree', texts('title'), ['Left', 'Right', 'Deep'])
    check('by #', texts('#title'), ['Left', 'Right', 'Deep'])
    check('quoted', texts('"title"'), ['Left', 'Right', 'Deep'])
    check('below the left panel', texts('title', left), ['Left'])
    check('below the right panel', texts('title', right), ['Right', 'Deep'])
    check('a child of the scope', texts('> title', right), ['Right'])
    check('a chain', texts('panel inner title'), ['Deep'])
    check('a chain of children', texts('panel > inner > title'), ['Deep'])
    check('a child skips no level', texts('panel > title'), ['Left', 'Right'])
    check('not above the scope', names('panel', left), [])
    check('not the scope itself', names('inner panel', right), [])
    check('a wildcard', names('far*'), ['far', 'farButton'])
    check('a type with a name', names('@MouseArea#cover'), ['cover'])
    check('types', api.find(null, 'title').map(handle => handle.type), ['Text', 'Text', 'Text'])
    check('an editor by type', names('@TextInput'), ['edit'])
    check('a property', names('[text="Right"]'), ['title'])
    check('contains', texts('@Text[text*="e"]', one('root')), ['Left', 'Deep'])
    check('a number', names('panel[width>=200]'), ['panel', 'panel'])
    check('has no such property', names('panel[nothing]'), [])
    check('hidden with :visible', names('hidden:visible'), [])
    check('hidden without', names('hidden'), ['hidden'])
    check(':disabled', names('@MouseArea:disabled'), ['disabledArea'])
    check(':enabled', names('disabledArea:enabled'), [])
    check('another alphabet', names('#ПользовательElementView:visible'), ['ПользовательElementView'])
    check('count', api.count(null, 'ok'), 2)
    check('limit', api.find(null, 'ok', { limit: 1 }).length, 1)
    check('parent', api.parent(one('title')).objectName, 'panel')
    check('children', api.children(right).map(handle => handle.objectName), ['title', 'ok', 'inner'])
    check('closest', api.closest(one('inner title'), 'panel').id, right)
    check('closest of nothing', api.closest(left, 'inner'), null)
    check('a structured selector', api.find(null, { objectName: 'ok', props: { enabled: true } }).length, 2)
    check('the same handle again', api.find(null, 'panel')[0].id, left)
    await rejects('a bad selector', () => api.find(null, 'a >'), 'Invalid selector')

    // ---- information ----
    let ok = one('ok', right)
    check('the box', round(api.info(ok).box), [200, 30, 80, 30])
    check('the size', [api.info(ok).width, api.info(ok).height], [80, 30])
    check('visible and enabled', [api.info(ok).visible, api.info(ok).enabled], [true, true])
    check('a hidden item', [api.info(one('hidden')).visible, round(api.info(one('hidden')).box)], [false, [5, 7, 50, 50]])
    check('a disabled item', api.info(one('disabledArea')).enabled, false)
    check('the parent', api.info(ok).parent.id, right)
    check('set and get', (api.set(one('edit'), 'text', 'xyz'), api.get(one('edit'), 'text')), 'xyz')
    check('an unknown property', api.get(ok, 'nothing'), null)
    await rejects('set of an unknown property', () => api.set(ok, 'nothing', 1), 'no property')
    check('the tree', api.tree(right, { depth: 1 }).children.map(node => node.objectName), ['title', 'ok', 'inner'])
    check('the dump', api.dump(right).split('\n').map(line => line.trim().split(' ').pop()), ['#panel', '#title', '#ok', '#inner', '#title'])

    // ---- actionability ----
    let free = api.actionability(ok)
    check('a free item', [free.ok, free.reasons, free.hit.relation, round(free.hit.at), free.hit.by], [true, [], 'self', [240, 45, 0, 0], null])
    check('an item over its own button', api.actionability(one('row0')).hit.relation, 'descendant')
    check('a hidden item cannot be clicked', api.actionability(one('hidden')).reasons, ['not visible'])
    check('a disabled item cannot', api.actionability(one('disabledArea')).reasons, ['is disabled'])
    check('a covered item says by what', api.actionability(one('covered')).reasons, ['is covered by MouseArea \'cover\''])

    // ---- the pointer ----
    await api.click(one('ok', left))
    check('a click', clicked(), 'left;')
    await api.click(ok, { position: { x: 3, y: 3 } })
    check('a click at a position', clicked(), 'right;')
    await rejects('a click on a covered item', () => api.click(one('covered')), 'NOT_ACTIONABLE')
    await api.click(one('covered'), { force: true })
    check('a forced click goes to what is on top', clicked(), '')
    await rejects('a click on a hidden item', () => api.click(one('hidden')), 'not visible')
    check('outside of its view', [api.info(one('farButton')).visibleBox, api.info(one('farButton')).visible], [null, false])
    await api.click(one('farButton'))
    check('a click scrolls to the item', [clicked(), api.get(one('scroller'), 'contentY') > 0], ['far;', true])
    await api.click(one('rowButton', one('row1')))
    check('a click in a list', clicked(), 'row1;')
    check('a row that is not built is not found', names('row49'), [])

    // ---- the keyboard ----
    let edit = one('edit')
    let edits = api.get(edit, 'edits')
    await api.fill(edit, 'Привет')
    check('fill', [api.get(edit, 'text'), api.info(edit).focus], ['Привет', true])
    check('the handlers of the editor run for each key', api.get(edit, 'edits') - edits, 6)
    await api.type(' 12')
    await api.press('Backspace')
    check('type and press', api.get(edit, 'text'), 'Привет 1')
    await api.press('Home')
    await api.press('Delete', { count: 2 })
    check('Home and Delete', api.get(edit, 'text'), 'ивет 1')
    await api.press('Control+a')
    await api.type('x')
    check('Control+a', api.get(edit, 'text'), 'x')
    await api.fill(edit, '')
    check('an empty text clears', api.get(edit, 'text'), '')
    await rejects('fill of no editor', () => api.fill(ok, 'x'), 'not a text editor')
    await rejects('an unknown key', () => api.press('Nothing'), 'Unknown key')

    // ---- items that come and go ----
    check('not built yet', names('late'), [])
    api.set(one('loader'), 'active', true)
    await settle()
    let late = one('late')
    check('built', [api.exists(late), api.get(late, 'text')], [true, 'late'])
    api.set(one('loader'), 'active', false)
    await settle()
    check('destroyed', api.exists(late), false)
    await rejects('a stale handle', () => api.info(late), 'STALE:')

    check('idle', await api.whenIdle({ timeout: 3000 }), true)
    check('no errors', api.errors(), [])
    return failed
}

module.exports = { DOCUMENT, run }
