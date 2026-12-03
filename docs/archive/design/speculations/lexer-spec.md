# Indigo Lexer Specification v0.1

## 1. Implementation

The reference compiler uses **re2c** to generate the lexer.

The lexer must remain a thin lexical layer:

```text
Source bytes
    ↓
re2c DFA lexer
    ↓
Token stream
    ↓
Parser
```

The lexer does not construct AST nodes.

Literal semantic conversion should be performed by a later stage where practical.

---

## 2. Source Encoding

Source files are UTF-8.

Identifiers are ASCII-only.

String and character literals may contain Unicode.

Invalid UTF-8 inside source text must produce a lexical error.

---

## 3. Token Structure

Recommended C representation:

```c
typedef struct IndigoToken {
    IndigoTokenKind kind;

    const char *begin;
    size_t length;

    uint32_t line;
    uint32_t column;
    uint32_t offset;
} IndigoToken;
```

The lexer should preserve the original source slice.

---

## 4. Identifiers

Pattern:

```text
[A-Za-z_][A-Za-z0-9_]*
```

Keywords are recognized case-insensitively.

Example:

```text
func
Func
FUNC
```

all map to `TOK_FUNC`.

Non-keyword identifiers preserve their original spelling.

---

## 5. Integer Literals

Supported:

```text
123
123_456
0xff
0xFF
0b1010
0B1010
```

Underscores are digit separators and are ignored semantically.

Recommended lexical patterns:

```text
DEC = [0-9] ([0-9_]* [0-9])?
HEX = "0" [xX] [0-9a-fA-F] ([0-9a-fA-F_]* [0-9a-fA-F])?
BIN = "0" [bB] [01] ([01_]* [01])?
```

The lexer should reject malformed separators such as:

```text
_123
123_
0x_FF
0b_10
```

The lexer emits one integer-literal token kind.

Exact numeric type selection is deferred to semantic analysis.

---

## 6. Floating-Point Literals

Examples:

```text
1.0
0.5
10.25
1e10
1.5e10
2.0e-3
```

Underscore support may be added consistently if desired, but v0.1 should avoid ambiguous placement rules.

The lexer emits `TOK_FLOAT_LITERAL`.

Exact destination type is resolved later.

---

## 7. String Literals

Syntax:

```indigo
"hello"
"hello\nworld"
"中文"
```

Supported escapes:

```text
\n
\r
\t
\\
\"
\'
\0
\xNN
\uNNNN
\UNNNNNNNN
```

`\u` and `\U` values must represent valid Unicode scalar values.

Strings are immutable at runtime.

---

## 8. Character Literals

Examples:

```indigo
'A'
'中'
'\n'
'\u4E2D'
```

A character literal must decode to exactly one Unicode scalar value.

The runtime semantic type is `char`.

---

## 9. Comments

Line comment:

```indigo
// comment
```

Block comment:

```indigo
/*
    comment
*/
```

Nested block comments are not required.

---

## 10. Newline Tokens

Newlines are syntactically relevant because Indigo does not use semicolons for ordinary statement termination.

The lexer should emit `TOK_NEWLINE`.

Rules:

- `\n` => newline
- `\r\n` => one newline
- bare `\r` may be accepted as newline for compatibility

The parser may suppress/ignore newlines contextually inside:

- `(...)`
- `[...]`
- `{...}` where grammar expects continuation
- query clauses
- initializer expressions

The lexer itself should not attempt high-level statement insertion.

---

## 11. Operators and Punctuation

Required tokens:

```text
+   -   *   /   %
++  --

+=  -=  *=  /=

=
==  !=
<   <=
>   >=

&&  ||  !

:
,
.
?
->

(
)
{
}
[
]

@
;
```

`;` is only used in the `for` header grammar.

---

## 12. Keyword Token Set

Recommended token kinds:

```text
TOK_MODULE
TOK_IMPORT

TOK_DATABASE
TOK_SCHEMA
TOK_TABLE
TOK_STRUCT
TOK_ENUM

TOK_EXTERN
TOK_NAMESPACE

TOK_VAR
TOK_CONST
TOK_FUNC
TOK_NEW

TOK_IF
TOK_ELSE
TOK_FOR
TOK_WHILE
TOK_BREAK
TOK_CONTINUE
TOK_RETURN
TOK_THROW

TOK_FROM
TOK_JOIN
TOK_LEFT
TOK_ON
TOK_WHERE
TOK_GROUP
TOK_BY
TOK_HAVING
TOK_ORDER
TOK_ASC
TOK_DESC
TOK_SKIP
TOK_TAKE
TOK_SELECT
TOK_DISTINCT

TOK_FIRST
TOK_SINGLE
TOK_COUNT
TOK_EXISTS

TOK_INSERT
TOK_UPDATE
TOK_DELETE
TOK_SET

TOK_TRANSACTION
TOK_ROLLBACK

TOK_CONSTRAINTS
TOK_INDEXES
TOK_PRIMARY
TOK_FOREIGN
TOK_REFERENCES
TOK_UNIQUE
TOK_NOTNULL
TOK_AUTO
TOK_CHECK

TOK_TRUE
TOK_FALSE
TOK_NULL

TOK_BOOL
TOK_CHAR
TOK_INT
TOK_INT32
TOK_INT64
TOK_UINT
TOK_UINT32
TOK_UINT64
TOK_FLOAT32
TOK_FLOAT64
TOK_DECIMAL
TOK_STRING
TOK_BYTES
TOK_DATE
TOK_TIME
TOK_DATETIME
```

---

## 13. General Token Kinds

```text
TOK_EOF
TOK_NEWLINE
TOK_IDENTIFIER

TOK_INT_LITERAL
TOK_FLOAT_LITERAL
TOK_STRING_LITERAL
TOK_CHAR_LITERAL
```

---

## 14. Error Tokens

The lexer should report lexical diagnostics for at least:

- invalid UTF-8
- unterminated string
- unterminated character literal
- invalid escape sequence
- invalid character literal width
- malformed integer prefix
- malformed numeric separator
- unknown source character

Recommended diagnostic data:

```text
source file
line
column
byte offset
source range
message
```

---

## 15. re2c Strategy

Recommended approach:

```text
lexer.re
  ↓ re2c
lexer_generated.c
```

The generated file should be considered a build artifact.

Recommended handwritten files:

```text
token.h
lexer.h
lexer.re
diagnostic.h
```

The lexer should:

1. skip horizontal whitespace
2. preserve newlines as tokens
3. skip comments
4. recognize identifiers
5. classify keywords case-insensitively
6. recognize literals
7. recognize punctuation/operators
8. report unknown input

---

## 16. Case-Insensitive Keyword Matching

Do not make the whole language case-insensitive.

Only keyword classification is case-insensitive.

Example source:

```indigo
var User : int = 1
var user : int = 2
```

`User` and `user` may remain distinct identifiers unless a later name-resolution rule says otherwise.

The lexer should compare identifier slices against the keyword table using ASCII case folding.

---

## 17. Recommended Lexer API

```c
typedef struct IndigoLexer IndigoLexer;

void indigo_lexer_init(
    IndigoLexer *lexer,
    const char *source,
    size_t length
);

IndigoToken indigo_lexer_next(IndigoLexer *lexer);
IndigoToken indigo_lexer_peek(IndigoLexer *lexer);
```

The exact public compiler API may differ, but lexer state should remain independent from parser state where possible.
