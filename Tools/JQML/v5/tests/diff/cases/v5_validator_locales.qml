import QtQuick
import QtTest

Item {
    id: root
    width: 400
    height: 200

    DoubleValidator { id: decimal; bottom: -128; top: 127; decimals: 2; notation: DoubleValidator.StandardNotation }
    IntValidator { id: integer; bottom: -5000; top: 5000 }
    TextInput { id: field; width: 300; height: 40; validator: decimal }

    function trace(label, text){
        field.text = text
        console.log(label, field.text, field.acceptableInput)
    }

    TestCase {
        name: "ValidatorLocales"
        when: windowShown

        function test_locales(){
            for (let name of ["C", "de_DE", "ru_RU", "fr_FR", "ar_EG"]){
                decimal.locale = name
                let loc = Qt.locale(name)
                root.trace(name + " L", "92" + loc.decimalPoint + "83")
                root.trace(name + " a", "3" + loc.decimalPoint + "01")
                root.trace(name + " b", "-10" + loc.decimalPoint + "04")
                root.trace(name + " range", "128" + loc.decimalPoint + "00")
                root.trace(name + " precision", "92" + loc.decimalPoint + "833")
            }
            decimal.locale = "de_DE"
            root.trace("grouping", "1.234,56")
            decimal.top = 5000
            root.trace("grouping wide", "1.234,56")
            root.trace("grouping malformed", "1.23,56")
            root.trace("fixup before", "3,14159")
            field.forceActiveFocus()
            keyClick(Qt.Key_Return)
            console.log("fixup after", field.text, field.acceptableInput)
            decimal.notation = DoubleValidator.ScientificNotation
            root.trace("exponent before", "1,5E3")
            keyClick(Qt.Key_Return)
            console.log("exponent after", field.text, field.acceptableInput)
            field.validator = integer
            for (let name of ["de_DE", "fr_FR", "ar_EG"]){
                integer.locale = name
                root.trace(name + " integer", "1" + Qt.locale(name).groupSeparator + "234")
            }
            field.validator = decimal
            decimal.locale = "ar_EG"
            root.trace("arabic digits", "١٢٫٣٤")
        }
    }
}
