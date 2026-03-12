# Indigo Grammar Draft v0.1

This grammar is an implementation-oriented draft, not yet a fully conflict-proven parser grammar.
The parser is expected to use recursive descent with a Pratt parser for general expressions.

Notation:

```text
A B        sequence
A | B      alternative
[A]        optional
{A}        zero or more
(A)        grouping
```

---

## 1. Lexical Units

```ebnf
identifier      = letter_or_underscore, { letter_or_digit_or_underscore } ;

integer_literal = decimal_integer
                | hexadecimal_integer
                | binary_integer ;

float_literal   = decimal_float ;

string_literal  = '"', { string_char }, '"' ;
char_literal    = "'", char_value, "'" ;
```

Identifiers are ASCII-only.

Keywords are case-insensitive.

---

## 2. Compilation Unit

```ebnf
compilation_unit =
    [ module_decl ],
    { import_decl },
    { top_level_decl } ;

module_decl =
    "module", qualified_name, newline ;

import_decl =
    "import", string_literal, newline ;

top_level_decl =
      database_decl
    | struct_decl
    | enum_decl
    | extern_decl
    | global_var_decl
    | global_const_decl
    | function_decl
    | attribute_prefixed_decl ;
```

---

## 3. Attributes

```ebnf
attribute_prefixed_decl =
    { attribute }, (
        database_decl
      | schema_decl
      | table_decl
      | struct_decl
      | enum_decl
      | function_decl
      | field_decl
    ) ;

attribute =
    "@", identifier,
    [ "(", [ argument_list ], ")" ],
    newline? ;
```

---

## 4. Names

```ebnf
qualified_name =
    identifier, { ".", identifier } ;
```

---

## 5. Types

```ebnf
type_ref =
    primary_type,
    { array_suffix },
    [ nullable_suffix ] ;

primary_type =
      builtin_type
    | qualified_name ;

builtin_type =
      "bool"
    | "char"
    | "int"
    | "int32"
    | "int64"
    | "uint"
    | "uint32"
    | "uint64"
    | "float32"
    | "float64"
    | "decimal"
    | "string"
    | "bytes"
    | "date"
    | "time"
    | "datetime" ;

array_suffix =
    "[", "]" ;

nullable_suffix =
    "?" ;
```

Note: parser/semantic rules should reject meaningless combinations as required.

---

## 6. Variable and Constant Declarations

```ebnf
local_var_decl =
    "var", identifier,
    [ ":", type_ref ],
    [ "=", expression ] ;

global_var_decl =
    local_var_decl, newline ;

local_const_decl =
    "const", identifier,
    [ ":", type_ref ],
    "=", expression ;

global_const_decl =
    local_const_decl, newline ;
```

A `var` declaration must contain either an explicit type or an initializer.

---

## 7. Structs

```ebnf
struct_decl =
    "struct", identifier, "{", newline,
        { struct_field_decl },
    "}", newline? ;

struct_field_decl =
    { attribute },
    identifier, ":", type_ref,
    [ "=", expression ],
    newline ;
```

---

## 8. Enums

```ebnf
enum_decl =
    "enum", identifier,
    [ ":", enum_base_type ],
    "{", newline,
        { enum_member_decl },
    "}", newline? ;

enum_base_type =
      "int"
    | "string" ;

enum_member_decl =
    identifier,
    [ "=", expression ],
    newline ;
```

If no backing type is specified, `int` is used.

---

## 9. Database / Schema / Table

```ebnf
database_decl =
    "database", identifier, "{", newline,
        { database_member },
    "}", newline? ;

database_member =
      schema_decl
    | table_decl ;

schema_decl =
    "schema", identifier, "{", newline,
        { table_decl },
    "}", newline? ;

table_decl =
    { attribute },
    "table", identifier, "{", newline,
        { table_member },
    "}", newline? ;

table_member =
      table_field_decl
    | constraints_block
    | indexes_block ;

table_field_decl =
    { attribute },
    identifier, ":", type_ref,
    { inline_field_modifier },
    [ "=", expression ],
    newline ;

inline_field_modifier =
      "primary"
    | "auto"
    | "notnull"
    | "unique" ;
```

---

## 10. Constraints

```ebnf
constraints_block =
    "constraints", "{", newline,
        { constraint_decl },
    "}", newline ;

constraint_decl =
      primary_constraint
    | foreign_constraint
    | check_constraint ;

primary_constraint =
    "primary", "(", identifier_list, ")", newline ;

foreign_constraint =
    "foreign", "(", identifier_list, ")",
    "references", qualified_name,
    ".", identifier,
    newline ;

check_constraint =
    "check", "(", expression, ")", newline ;
```

v0.1 foreign-key grammar currently assumes one referenced field.
Composite referenced keys may be extended later.

---

## 11. Indexes

```ebnf
indexes_block =
    "indexes", "{", newline,
        { index_decl },
    "}", newline ;

index_decl =
      "index", "(", identifier_list, ")", newline
    | "unique", "(", identifier_list, ")", newline ;
```

---

## 12. Extern Declarations

```ebnf
extern_decl =
      extern_function_decl
    | extern_namespace_decl ;

extern_function_decl =
    "extern", function_signature, newline ;

extern_namespace_decl =
    "extern", "namespace", identifier,
    "{", newline,
        { extern_namespace_function_decl },
    "}", newline? ;

extern_namespace_function_decl =
    function_signature, newline ;
```

---

## 13. Functions

```ebnf
function_decl =
    function_signature,
    block ;

function_signature =
    "func", identifier,
    "(", [ parameter_list ], ")",
    [ ":", type_ref ] ;

parameter_list =
    parameter,
    { ",", parameter } ;

parameter =
    identifier, ":", type_ref ;
```

`func init()` is reserved as the module initialization function.

---

## 14. Blocks and Statements

```ebnf
block =
    "{", newline,
        { statement },
    "}" ;

statement =
      variable_statement
    | constant_statement
    | expression_statement
    | if_statement
    | for_statement
    | while_statement
    | break_statement
    | continue_statement
    | return_statement
    | throw_statement
    | insert_statement
    | update_statement
    | delete_statement
    | transaction_statement
    | rollback_statement
    | newline ;

variable_statement =
    local_var_decl, newline ;

constant_statement =
    local_const_decl, newline ;

expression_statement =
    expression, newline ;

break_statement =
    "break", newline ;

continue_statement =
    "continue", newline ;

return_statement =
    "return", [ expression ], newline ;

throw_statement =
    "throw", expression, newline ;

rollback_statement =
    "rollback", newline ;
```

---

## 15. if

```ebnf
if_statement =
    "if", expression, block,
    { "else", "if", expression, block },
    [ "else", block ] ;
```

---

## 16. for

The separators inside the header are literal semicolons.

```ebnf
for_statement =
    "for",
    [ for_init ], ";",
    [ expression ], ";",
    [ expression ],
    block ;

for_init =
      local_var_decl
    | expression ;
```

Example:

```indigo
for var i : int = 0; i < 10; i++ {
}
```

---

## 17. while

```ebnf
while_statement =
    "while", expression, block ;
```

---

## 18. Expressions

General expressions are parsed using precedence rules.

```ebnf
expression =
    assignment_expression ;
```

Suggested precedence, highest to lowest:

```text
postfix:
    call ()
    index []
    member .
    postfix ++ --

prefix:
    ! + - ++ --

multiplicative:
    * / %

additive:
    + -

relational:
    < <= > >=

equality:
    == !=

logical-and:
    &&

logical-or:
    ||

assignment:
    = += -= *= /=
```

No ternary operator exists.

---

## 19. Primary Expressions

```ebnf
primary_expression =
      identifier
    | literal
    | "null"
    | "true"
    | "false"
    | new_expression
    | query_expression
    | single_query_expression
    | "(", expression, ")" ;

literal =
      integer_literal
    | float_literal
    | string_literal
    | char_literal ;
```

---

## 20. new

```ebnf
new_expression =
      object_new
    | array_new ;

object_new =
    "new", type_ref_without_suffixes,
    "{", newline?,
        { object_initializer_entry },
    "}" ;

object_initializer_entry =
    identifier, ":", expression, [ "," ], newline? ;

array_new =
      "new", type_ref_without_suffixes,
      "[", [ expression ], "]"
    | "new", type_ref_without_suffixes,
      "[", "]",
      "{", [ expression_list ], "}" ;
```

---

## 21. Query Expressions

```ebnf
query_expression =
    from_clause,
    { join_clause },
    [ where_clause ],
    [ group_by_clause ],
    [ having_clause ],
    [ order_clause ],
    [ skip_clause ],
    [ take_clause ],
    select_clause ;

single_query_expression =
      "first", query_expression
    | "single", query_expression
    | "count", query_expression
    | "exists", query_expression ;
```

---

## 22. Query Clauses

```ebnf
from_clause =
    "from", qualified_name, identifier ;

join_clause =
      "join", qualified_name, identifier,
      "on", expression
    | "left", "join", qualified_name, identifier,
      "on", expression ;

where_clause =
    "where", expression ;

group_by_clause =
    "group", "by", expression_list ;

having_clause =
    "having", expression ;

order_clause =
    "order", order_item,
    { ",", order_item } ;

order_item =
    expression, [ "asc" | "desc" ] ;

skip_clause =
    "skip", expression ;

take_clause =
    "take", expression ;

select_clause =
    "select",
    [ "distinct" ],
    projection_expression ;
```

---

## 23. Projection

```ebnf
projection_expression =
      expression
    | anonymous_object_projection ;

anonymous_object_projection =
    "{", newline?,
        { object_initializer_entry },
    "}" ;
```

Named struct projection is simply a `new_expression`.

---

## 24. Insert

```ebnf
insert_statement =
    "insert", expression, newline ;
```

Examples:

```indigo
insert user

insert new User {
    name: "Alice"
}
```

---

## 25. Update

```ebnf
update_statement =
    "update", qualified_name, identifier, newline?,
    [ "where", expression, newline? ],
    "set", "{", newline,
        { update_assignment },
    "}", newline? ;

update_assignment =
    assignable_expression,
    assignment_operator,
    expression,
    newline ;
```

---

## 26. Delete

```ebnf
delete_statement =
    "delete", qualified_name, identifier, newline?,
    [ "where", expression ],
    newline ;
```

---

## 27. Transaction

```ebnf
transaction_statement =
    "transaction", block ;
```

---

## 28. Helpers

```ebnf
identifier_list =
    identifier, { ",", identifier } ;

expression_list =
    expression, { ",", expression } ;

argument_list =
    expression_list ;
```

---

## 29. Reserved v0.1 Keywords

```text
module
import

database
schema
table
struct
enum

extern
namespace

var
const
func
new

if
else
for
while
break
continue
return
throw

from
join
left
on
where
group
by
having
order
asc
desc
skip
take
select
distinct

first
single
count
exists

insert
update
delete
set

transaction
rollback

constraints
indexes
primary
foreign
references
unique
notnull
auto
check

true
false
null

bool
char
int
int32
int64
uint
uint32
uint64
float32
float64
decimal
string
bytes
date
time
datetime
```

Keyword recognition is case-insensitive.
