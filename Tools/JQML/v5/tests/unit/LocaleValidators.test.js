const test = require('node:test')
const assert = require('node:assert/strict')
const { runtimes } = require('./runtimes')

for(const [name, load] of runtimes){
    const { engine, types, Qt } = load()
    const { DoubleValidator, IntValidator, TextInput } = types
    test.after(() => engine.stop())

    test(name + ': LAB decimals use the default locale and revalidate when the locale changes', () => {
        let validator, input
        engine.batch(() => {
            validator = new DoubleValidator(null)
            assert.equal(validator.locale, Qt.locale().name)
            validator.locale = 'de_DE'
            validator.bottom = -128
            validator.top = 127
            validator.decimals = 2
            input = new TextInput(null)
            input.validator = validator
        })
        for(const text of ['92,83', '3,01', '-10,04']){
            engine.batch(() => input.text = text)
            assert.equal(input.acceptableInput, true, text)
        }
        engine.batch(() => input.text = '128,00')
        assert.equal(input.acceptableInput, false)
        engine.batch(() => input.text = '92,833')
        assert.equal(input.acceptableInput, false)
        engine.batch(() => input.text = '92,83')
        engine.batch(() => validator.locale = 'C')
        assert.equal(input.acceptableInput, false)
        engine.batch(() => input.text = '92.83')
        assert.equal(input.acceptableInput, true)
        engine.batch(() => { input.destroy(); validator.destroy() })
    })

    test(name + ': numeric validators decode locale grouping, digits and signs and localize fixup', () => {
        let double, integer
        engine.batch(() => {
            double = new DoubleValidator(null)
            double.locale = 'de_DE'
            double.notation = DoubleValidator.StandardNotation
            double.decimals = 2
            integer = new IntValidator(null)
            integer.locale = 'de_DE'
        })
        assert.equal(double.$validate('1.234,56'), 2)
        assert.equal(double.$fixup('1.234,567'), '1234,57')
        engine.batch(() => double.notation = DoubleValidator.ScientificNotation)
        assert.equal(double.$fixup('1,5E3'), '1,50E+03')
        engine.batch(() => double.notation = DoubleValidator.StandardNotation)
        assert.equal(integer.$validate('1.234'), 2)
        assert.equal(integer.$fixup('001.234'), '1234')
        engine.batch(() => { double.locale = 'fr_FR'; integer.locale = 'fr_FR' })
        assert.equal(double.$validate('1\u202f234,56'), 2)
        assert.equal(integer.$validate('1\u202f234'), 2)
        engine.batch(() => { double.locale = 'ar_EG'; integer.locale = 'ar_EG' })
        assert.equal(double.$validate('١٢٫٣٤'), 2)
        assert.equal(double.$fixup('١٢٫٣٤٥'), '١٢٫٣٥')
        assert.equal(integer.$validate('١٬٢٣٤'), 2)
        engine.batch(() => { double.destroy(); integer.destroy() })
    })
}
