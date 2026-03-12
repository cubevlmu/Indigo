# Indigo Language Specification v0.1

> Status: Draft / Frozen Core
>
> Indigo is a statically typed, database-first scripting language designed to run inside a portable runtime.
> Applications call compiled Indigo modules through a host connector API. Indigo code executes business logic
> and performs database operations through runtime-provided database connectors.

---

## 1. Design Goals

Indigo v0.1 is designed around these principles:

- Statically typed.
- Database-first, but not a pure database DSL.
- Script-oriented rather than object-oriented.
- No classes, inheritance, interfaces, methods, or generics.
- No function overloading.
- Explicit variable declarations.
- Explicit object construction with `new`.
- Explicit `return`.
- C-like `for`, but without parentheses.
- Go-like block/control-flow visual style.
- SQL/LINQ-like query expressions.
- Host-native functions through `extern`.
- Portable runtime specification.
- Automatic memory management.
- SQLite and MySQL as initial SQL backends.

---

## 2. Source Files and Modules

Each source file may declare a module:

```indigo
module blog.users
```

Imports use file paths:

```indigo
import "models/user.ind"
import "common/time.ind"
```

Import aliases are not supported.

A module may define:

- imports
- databases
- schemas
- tables
- structs
- enums
- extern functions/namespaces
- global variables
- constants
- `init`
- ordinary functions

All ordinary functions are callable by the host runtime by default.

---

## 3. Comments

```indigo
// line comment

/*
    block comment
*/
```

Nested block comments are not required in v0.1.

---

## 4. Identifiers and Keywords

Identifiers use ASCII syntax:

```text
[A-Za-z_][A-Za-z0-9_]*
```

String and character literal content may contain UTF-8.

Keywords are case-insensitive.

Therefore:

```text
func
Func
FUNC
```

are all recognized as the `func` keyword.

Identifiers preserve their original spelling.

---

## 5. Statements and Line Termination

Indigo does not use semicolons.

A newline normally terminates a statement.

Statements may continue naturally across lines while inside:

- parentheses
- brackets
- braces
- object initializers
- array initializers
- query expressions
- multiline expressions where the grammar is incomplete

Example:

```indigo
var user : User = new User {
    name: "Alice"
    age: 18
}
```

---

## 6. Primitive Types

### 6.1 Core types

```text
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

There is no `void` type.

A function without a return type is a no-value-returning function.

Example:

```indigo
func LogUser(user : User) {
    log(user.name)
}
```

---

## 7. Character Type

`char` represents one Unicode scalar value.

Examples:

```indigo
var a : char = 'A'
var b : char = '中'
```

A runtime may store `char` internally as a 32-bit unsigned scalar value.

---

## 8. Nullable Types

Nullable types use `?`:

```indigo
string?
User?
int?
```

`null` may only be assigned to nullable types.

Valid:

```indigo
var name : string? = null
```

Invalid:

```indigo
var name : string = null
```

Nullable checking is performed statically.

---

## 9. Arrays

Array type syntax:

```indigo
User[]
int[]
string[]
```

Arrays are dynamically resizable.

Creation:

```indigo
var users : User[] = new User[] {}
var values : int[] = new int[10]
var nums : int[] = new int[] { 1, 2, 3 }
```

Required v0.1 array operations:

```text
length
append
removeAt
clear
```

Index access:

```indigo
users[0]
```

Assignment:

```indigo
users[0] = user
```

---

## 10. Variables and Constants

Explicit declaration:

```indigo
var name : string = "Alice"
var age : int = 18
```

Local type inference is allowed:

```indigo
var age = 18
var name = "Alice"
```

Constants:

```indigo
const MaxCount : int = 100
const DefaultName = "guest"
```

Function parameters and struct/table fields must have explicit types.

---

## 11. Reference Semantics

All heap objects use reference semantics.

This includes at minimum:

- struct instances
- table entities
- arrays
- strings
- bytes

Example:

```indigo
var a : User = new User {
    name: "Alice"
}

var b : User = a
```

`a` and `b` refer to the same object.

For reference objects, `==` and `!=` perform identity comparison unless a future type-specific rule says otherwise.

Strings are immutable.

---

## 12. Automatic Memory Management

Indigo requires automatic memory management.

The language specification does not mandate a specific algorithm.

A conforming runtime may use:

- tracing GC
- ARC with cycle handling
- arenas
- another automatic strategy

The reference C runtime is expected to use a simple single-threaded tracing GC initially.

---

## 13. Structs

Structs define plain data models.

They do not support methods, inheritance, interfaces, visibility modifiers, or generic parameters.

```indigo
struct UserInfo {
    id : int64
    name : string
    age : int = 0
}
```

Instantiation always uses `new`:

```indigo
var info : UserInfo = new UserInfo {
    id: 1
    name: "Alice"
}
```

---

## 14. Enums

Enums support `int` or `string` storage.

Default storage type is `int`.

```indigo
enum UserStatus {
    Pending
    Active
    Disabled
}
```

Explicit integer enum:

```indigo
enum UserStatus : int {
    Pending = 0
    Active = 1
    Disabled = 2
}
```

String enum:

```indigo
enum UserStatus : string {
    Pending = "pending"
    Active = "active"
    Disabled = "disabled"
}
```

Member access:

```indigo
UserStatus.Active
```

No other enum backing types are supported in v0.1.

---

## 15. Functions

Syntax:

```indigo
func Add(a : int, b : int) : int {
    return a + b
}
```

No-return function:

```indigo
func Log(message : string) {
    log(message)
}
```

Rules:

- `return` is explicit.
- No multiple return values.
- No function overloading.
- No default parameters.
- No named arguments.
- All ordinary functions are host-callable by default.

Call syntax:

```indigo
foo(a, b)
```

---

## 16. init Function

Each module may define at most one:

```indigo
func init() {
    ...
}
```

Rules:

- `init` is called only by the runtime.
- The host cannot call `init`.
- Module initialization occurs in dependency order.
- `init` has no parameters.
- `init` has no return value.

---

## 17. Extern Functions

Native/runtime-provided functions are declared without a body:

```indigo
extern func log(message : string)
extern func now() : datetime
```

Native namespaces group related functions:

```indigo
extern namespace crypto {
    func hash(data : bytes) : bytes
    func random(size : int) : bytes
}
```

Usage:

```indigo
var digest : bytes = crypto.hash(data)
```

Extern namespaces are not OOP constructs.

They provide only symbol grouping.

---

## 18. Control Flow

### 18.1 if

No parentheses around conditions.

```indigo
if age >= 18 {
    ...
} else if age >= 13 {
    ...
} else {
    ...
}
```

Braces are always required.

### 18.2 for

C-style three-clause loop without parentheses:

```indigo
for var i : int = 0; i < 10; i++ {
    ...
}
```

The semicolons inside the `for` header are syntactic separators and are required.

Outside `for` headers, Indigo does not use semicolons.

### 18.3 while

```indigo
while running {
    ...
}
```

### 18.4 break / continue

```indigo
break
continue
```

### 18.5 Unsupported control flow in v0.1

Not supported:

- `switch`
- `do while`
- ternary `?:`
- `foreach`

---

## 19. Errors

v0.1 uses a minimal throw mechanism:

```indigo
throw "user not found"
```

There is no `try/catch` in v0.1.

A thrown error aborts normal execution and propagates to the runtime/host.

Database execution errors also propagate as runtime errors.

---

## 20. Operators

Arithmetic:

```text
+ - * / %
```

Increment/decrement:

```text
++ --
```

Assignment:

```text
= += -= *= /=
```

Comparison:

```text
== != < <= > >=
```

Logical:

```text
&& || !
```

Member/index access:

```text
.
[]
```

Nullable marker:

```text
?
```

---

## 21. Numeric Conversion

Implicit conversion is allowed only for safe widening conversions.

Examples:

```indigo
var a : int64 = 10
var b : float64 = a
```

Implicit narrowing conversion is forbidden.

String/numeric automatic conversion is forbidden.

Example:

```indigo
"123" == 123
```

is a compile-time type error.

---

## 22. Database Model

Indigo source may declare multiple logical databases.

```indigo
database Main {
    ...
}

database Analytics {
    ...
}
```

A database declaration does not contain connection strings or credentials.

The host/runtime binds logical databases to database connectors.

Conceptually:

```c
indigo_bind_database(runtime, "Main", connector);
```

The SQL dialect is determined by the bound connector/backend, not by Indigo source.

---

## 23. Schemas

Schemas are nested inside logical databases:

```indigo
database Main {
    schema App {
        ...
    }
}
```

The same database/schema may be reopened across files/modules and merged by the compiler.

SQLite backends may treat schema as a logical namespace if the underlying engine cannot represent the same semantics directly.

---

## 24. Tables

A table is both:

1. a database schema declaration
2. a statically typed entity model

Example:

```indigo
database Main {
    schema App {
        table User {
            id : int64 primary auto
            name : string notnull
            age : int = 0
            email : string?
        }
    }
}
```

Table entities may be instantiated:

```indigo
var user : User = new User {
    name: "Alice"
    age: 18
}
```

---

## 25. Field Constraints

Simple single-field constraints may appear inline:

```indigo
id : int64 primary auto
name : string notnull unique
age : int = 0
email : string?
```

Supported v0.1 inline concepts include:

- `primary`
- `auto`
- `notnull`
- `unique`
- default value using `=`

---

## 26. Table Constraints

Complex or multi-field constraints use a dedicated block:

```indigo
table UserRole {
    userId : int64
    roleId : int64

    constraints {
        primary(userId, roleId)
        foreign(userId) references User.id
        foreign(roleId) references Role.id
    }
}
```

Check constraints:

```indigo
constraints {
    check(age >= 0)
}
```

---

## 27. Indexes

Indexes use a separate block:

```indigo
indexes {
    index(name)
    index(age, status)
    unique(email)
}
```

Named indexes may be added later without changing the basic table model.

---

## 28. Metadata Attributes

Optional metadata uses `@`.

Example:

```indigo
@name("users")
table User {
    @name("user_id")
    id : int64 primary auto
}
```

The default SQL mapping uses the Indigo declaration name directly.

Attributes are intended as escape hatches, not required boilerplate.

---

## 29. Query Expressions

Query expressions are first-class expressions.

Example:

```indigo
var users : User[] =
    from User u
    where u.age >= 18
    order u.age desc
    select u
```

They may be returned directly:

```indigo
func GetAdults(minAge : int) : User[] {
    return from User u
        where u.age >= minAge
        order u.age desc
        select u
}
```

---

## 30. Query Clauses

v0.1 supports:

```text
from
join
left join
on
where
group by
having
order
asc
desc
skip
take
select
select distinct
```

Example:

```indigo
return from Post p
    left join User u on p.userId == u.id
    where u.active
    order p.createdAt desc, p.id desc
    skip 0
    take 20
    select {
        title: p.title
        author: u.name
    }
```

---

## 31. Projection

A query may return an entity:

```indigo
select u
```

A named struct:

```indigo
select new UserInfo {
    id: u.id
    name: u.name
}
```

Anonymous projection syntax is reserved for implementation in v0.1 if supported by the compiler:

```indigo
select {
    id: u.id
    name: u.name
}
```

If anonymous projections are implemented, the compiler must synthesize a static anonymous record type.

---

## 32. Aggregation

Example:

```indigo
return from Order o
    group by o.userId
    having count(o.id) > 5
    select {
        userId: o.userId
        count: count(o.id)
        total: sum(o.price)
    }
```

Initial aggregate functions:

```text
count
sum
avg
min
max
```

---

## 33. Single-Value Query Prefixes

Single-result operations are prefixes:

```indigo
var user : User? =
    first from User u
    where u.id == id
    select u
```

Supported forms:

```text
first from ...
single from ...
count from ...
exists from ...
```

Exact empty/multiple-row runtime semantics are defined in the database specification.

---

## 34. Subqueries

Subqueries are supported in v0.1.

Example:

```indigo
return from User u
    where exists (
        from Post p
        where p.userId == u.id
        select p
    )
    select u
```

CTEs are deferred to v0.2.

---

## 35. Insert

Direct construction:

```indigo
insert new User {
    name: "Alice"
    age: 18
}
```

Existing entity:

```indigo
var user : User = new User {
    name: "Alice"
    age: 18
}

insert user
```

Backends may use `RETURNING`, last-insert-id, or another connector capability to materialize generated values.

---

## 36. Update

```indigo
update User u
where u.id == id
set {
    u.name = name
    u.age = age
}
```

---

## 37. Delete

```indigo
delete User u
where u.id == id
```

---

## 38. Transactions

```indigo
transaction {
    ...
}
```

Semantics:

- normal block completion => commit
- thrown/runtime/database error => rollback
- explicit `rollback` is allowed

Example:

```indigo
transaction {
    update Account a
    where a.id == source
    set {
        a.balance -= amount
    }

    if amount <= 0 {
        rollback
    }

    update Account a
    where a.id == destination
    set {
        a.balance += amount
    }
}
```

No explicit `commit` statement is required.

---

## 39. Example Module

```indigo
module blog.users

import "common/time.ind"

extern func log(message : string)
extern func now() : datetime

enum UserStatus : string {
    Pending = "pending"
    Active = "active"
}

database Main {
    schema App {
        @name("users")
        table User {
            id : int64 primary auto
            name : string notnull
            age : int = 0
            email : string?
            status : UserStatus = UserStatus.Pending

            indexes {
                index(name)
                unique(email)
            }
        }
    }
}

struct UserInfo {
    id : int64
    name : string
}

var cache : User[] = new User[] {}

func init() {
    log("blog.users initialized")
}

func CreateUser(name : string, age : int) : User {
    if age < 0 {
        throw "invalid age"
    }

    var user : User = new User {
        name: name
        age: age
        status: UserStatus.Active
    }

    insert user
    return user
}

func FindAdults(minAge : int) : UserInfo[] {
    return from User u
        where u.age >= minAge
        order u.age desc
        select new UserInfo {
            id: u.id
            name: u.name
        }
}

func FindUser(id : int64) : User? {
    return first from User u
        where u.id == id
        select u
}

func DeleteUser(id : int64) {
    delete User u
    where u.id == id
}
```

---

## 40. Explicitly Out of Scope for v0.1

The following are not part of v0.1:

- OOP
- classes
- methods
- inheritance
- interfaces
- access modifiers
- generics
- function overloading
- default arguments
- named arguments
- multiple return values
- switch
- do-while
- foreach
- ternary operator
- try/catch
- CTE
- recursive CTE
- window functions
- stored procedures
- triggers
- role/user/grant/revoke syntax
- direct database credentials in source
- multithreading
