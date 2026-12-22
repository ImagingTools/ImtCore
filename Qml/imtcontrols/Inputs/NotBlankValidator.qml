// RegularExpressionValidator needs QtQuick 2.14 or later
import QtQuick 2.15

/**
 * NotBlankValidator
 *
 * Accepts a text with at least one character that is not a space: the check of a required name.
 * Used as textInputValidator of a TextInputElementView with showErrorWhenInvalid.
 */
RegularExpressionValidator {
	regularExpression: /^(?!\s*$).+/
}
