module.exports = {
  primitive: $ => choice(
    $.number,
    $.boolean
  ),
  number: $ => {
    const decimalDigits = /\d(_?\d)*/
    const exponentPart = seq(choice('e', 'E'), optional(choice('-', '+')), decimalDigits)

    // An integer after a radix prefix, or a float such as 0x1.999ap-4: perl
    // takes the point only with the binary exponent after it (0x1.8 is 0x1
    // joined to 8). It reads a `_` after the prefix too, with a warning.
    const radixLiteral = (prefix, digits, { pointFirst = true } = {}) => {
      const integer = seq(optional('_'), digits)
      const fraction = seq('.', optional(digits))
      const mantissa = pointFirst
        ? choice(seq(integer, optional(fraction)), seq('.', digits))
        : seq(integer, optional(fraction))
      return seq(prefix, choice(
        integer,
        seq(mantissa, choice('p', 'P'), optional(choice('-', '+')), decimalDigits)
      ))
    }

    const octalDigits = /[0-7](_?[0-7])*/
    const hexLiteral = radixLiteral(choice('0x', '0X'), /[\da-fA-F](_?[\da-fA-F])*/)
    const binaryLiteral = radixLiteral(choice('0b', '0B'), /[0-1](_?[0-1])*/)
    const octalLiteral = choice(
      radixLiteral(choice('0o', '0O'), octalDigits),
      // `0.5` is decimal, so a point right after the 0 does not make one
      radixLiteral('0', octalDigits, { pointFirst: false })
    )

    const decimalIntegerLiteral = choice(
      '0',
      seq(/[1-9]/, optional(seq(optional('_'), decimalDigits)))
    )

    const decimalLiteral = choice(
      // 111.555e99
      seq(decimalIntegerLiteral, '.', optional(decimalDigits), optional(exponentPart)),
      // .555e99
      seq('.', decimalDigits, optional(exponentPart)),
      // 111e99
      seq(decimalIntegerLiteral, exponentPart),
      // 111
      decimalDigits
    )

    return token(choice(
      decimalLiteral,
      hexLiteral,
      binaryLiteral,
      octalLiteral
    ))
  },
  boolean: $ => choice('true', 'false')
}
