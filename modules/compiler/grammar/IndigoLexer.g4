lexer grammar IndigoLexer;

options {
    caseInsensitive = true;
}

// ----- Keywords -----
MODULE       : 'module';
IMPORT       : 'import';

DATABASE     : 'database';
SCHEMA       : 'schema';
TABLE        : 'table';
STRUCT       : 'struct';
ENUM         : 'enum';

EXTERN       : 'extern';
NAMESPACE    : 'namespace';

VAR          : 'var';
CONST        : 'const';
FUNC         : 'func';
NEW          : 'new';

IF           : 'if';
ELSE         : 'else';
FOR          : 'for';
WHILE        : 'while';
BREAK        : 'break';
CONTINUE     : 'continue';
RETURN       : 'return';
THROW        : 'throw';

FROM         : 'from';
JOIN         : 'join';
LEFT         : 'left';
ON           : 'on';
WHERE        : 'where';
GROUP        : 'group';
BY           : 'by';
HAVING       : 'having';
ORDER        : 'order';
ASC          : 'asc';
DESC         : 'desc';
SKIP_KW      : 'skip';
TAKE         : 'take';
SELECT       : 'select';
DISTINCT     : 'distinct';

FIRST        : 'first';
SINGLE       : 'single';
COUNT        : 'count';
EXISTS       : 'exists';

INSERT       : 'insert';
UPDATE       : 'update';
DELETE       : 'delete';
SET          : 'set';

TRANSACTION  : 'transaction';
ROLLBACK     : 'rollback';

CONSTRAINTS  : 'constraints';
INDEXES      : 'indexes';
PRIMARY      : 'primary';
FOREIGN      : 'foreign';
REFERENCES   : 'references';
UNIQUE       : 'unique';
NOTNULL      : 'notnull';
AUTO         : 'auto';
CHECK        : 'check';

TRUE         : 'true';
FALSE        : 'false';
NULL         : 'null';

BOOL         : 'bool';
CHAR         : 'char';
INT          : 'int';
INT32        : 'int32';
INT64        : 'int64';
UINT         : 'uint';
UINT32       : 'uint32';
UINT64       : 'uint64';
FLOAT32      : 'float32';
FLOAT64      : 'float64';
DECIMAL      : 'decimal';
STRING       : 'string';
BYTES        : 'bytes';
DATE         : 'date';
TIME         : 'time';
DATETIME     : 'datetime';

// ----- Operators / punctuation -----
PLUS_PLUS    : '++';
MINUS_MINUS  : '--';

PLUS_EQUAL   : '+=';
MINUS_EQUAL  : '-=';
STAR_EQUAL   : '*=';
SLASH_EQUAL  : '/=';

EQUAL_EQUAL  : '==';
BANG_EQUAL   : '!=';
LESS_EQUAL   : '<=';
GREATER_EQUAL: '>=';

AND_AND      : '&&';
OR_OR        : '||';

ARROW        : '->';

PLUS         : '+';
MINUS        : '-';
STAR         : '*';
SLASH        : '/';
PERCENT      : '%';

EQUAL        : '=';
BANG         : '!';
LESS         : '<';
GREATER      : '>';

COLON        : ':';
COMMA        : ',';
DOT          : '.';
QUESTION     : '?';
AT           : '@';
SEMICOLON    : ';';

LPAREN       : '(';
RPAREN       : ')';
LBRACE       : '{';
RBRACE       : '}';
LBRACKET     : '[';
RBRACKET     : ']';

// ----- Literals -----
FLOAT_LITERAL
    : DIGITS '.' DIGITS EXPONENT?
    | DIGITS EXPONENT
    ;

HEX_INTEGER
    : '0x' HEX_DIGIT (HEX_DIGIT | '_' HEX_DIGIT)*
    ;

BINARY_INTEGER
    : '0b' [01] ([01] | '_' [01])*
    ;

DECIMAL_INTEGER
    : DIGIT (DIGIT | '_' DIGIT)*
    ;

STRING_LITERAL
    : '"' (ESCAPE_SEQUENCE | ~["\\\r\n])* '"'
    ;

CHAR_LITERAL
    : '\'' (ESCAPE_SEQUENCE | ~['\\\r\n]) '\''
    ;

// ASCII-only identifiers. Keywords above win on equal-length matches.
IDENTIFIER
    : [a-z_] [a-z0-9_]*
    ;

// ----- Newlines / trivia -----
NEWLINE
    : '\r\n'
    | '\n'
    | '\r'
    ;

LINE_COMMENT
    : '//' ~[\r\n]* -> channel(HIDDEN)
    ;

BLOCK_COMMENT
    : '/*' .*? '*/' -> channel(HIDDEN)
    ;

WS
    : [ \t\f\u000B]+ -> channel(HIDDEN)
    ;

// Keep unknown input visible to the parser/error listener instead of silently skipping.
UNEXPECTED_CHAR
    : .
    ;

// ----- Fragments -----
fragment DIGIT
    : [0-9]
    ;

fragment DIGITS
    : DIGIT+
    ;

fragment HEX_DIGIT
    : [0-9a-f]
    ;

fragment EXPONENT
    : [e] [+-]? DIGITS
    ;

// Exact escape semantics (\xNN, \uNNNN, \UNNNNNNNN and Unicode scalar
// validation) are validated by the frontend literal decoder after lexing.
fragment ESCAPE_SEQUENCE
    : '\\' (
          [nrt\\'"0]
        | 'x' HEX_DIGIT HEX_DIGIT
        | 'u' HEX_DIGIT HEX_DIGIT HEX_DIGIT HEX_DIGIT
        | 'U' HEX_DIGIT HEX_DIGIT HEX_DIGIT HEX_DIGIT
              HEX_DIGIT HEX_DIGIT HEX_DIGIT HEX_DIGIT
      )
    ;
