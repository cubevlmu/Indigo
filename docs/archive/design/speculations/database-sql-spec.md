# Indigo Database and SQL Mapping Specification v0.1

## 1. Scope

v0.1 targets:

- SQLite
- MySQL

The frontend must not directly generate backend-specific SQL during parsing.

Required lowering path:

```text
Indigo AST
    ↓
Semantic Analysis
    ↓
Typed AST
    ↓
Query IR / Schema IR
    ↓
SQL Backend
    ├─ SQLite
    └─ MySQL
```

---

## 2. Logical Databases

Indigo source declares logical database names:

```indigo
database Main {
}
```

A logical database is bound by the runtime/host to a database connector.

Source code contains no credentials.

---

## 3. Schema Mapping

```indigo
database Main {
    schema App {
        table User {
            ...
        }
    }
}
```

Backend mapping is implementation-defined where the target engine differs in schema semantics.

The compiler/runtime must preserve Indigo-level qualification:

```text
Main.App.User
```

---

## 4. Table Mapping

Default:

```indigo
table User
```

maps to SQL identifier:

```text
User
```

Optional mapping:

```indigo
@name("users")
table User
```

maps to:

```text
users
```

Same rule applies to fields.

---

## 5. Primitive Type Mapping

Exact backend mapping belongs to backend code.

Suggested logical mapping:

| Indigo | SQLite | MySQL |
|---|---|---|
| bool | INTEGER | BOOLEAN/TINYINT |
| char | TEXT | VARCHAR / character-compatible |
| int | INTEGER | INT |
| int32 | INTEGER | INT |
| int64 | INTEGER | BIGINT |
| uint | INTEGER with range check | INT UNSIGNED |
| uint32 | INTEGER with range check | INT UNSIGNED |
| uint64 | INTEGER/encoded strategy | BIGINT UNSIGNED |
| float32 | REAL | FLOAT |
| float64 | REAL | DOUBLE |
| decimal | NUMERIC/TEXT policy | DECIMAL |
| string | TEXT | TEXT/VARCHAR |
| bytes | BLOB | BLOB |
| date | TEXT/INTEGER policy | DATE |
| time | TEXT/INTEGER policy | TIME |
| datetime | TEXT/INTEGER policy | DATETIME |

The exact SQLite representation must be documented by the backend because SQLite uses dynamic typing.

---

## 6. Nullability

```indigo
email : string?
```

allows SQL NULL.

```indigo
email : string
```

is non-nullable at the Indigo type level.

`notnull` may be used explicitly for schema clarity, but non-nullable field types already imply non-null semantic intent.

Backend generation should avoid contradictory declarations.

---

## 7. Primary Keys and Auto Values

```indigo
id : int64 primary auto
```

maps to the closest backend-supported auto-generated primary-key mechanism.

SQLite and MySQL implementations may differ internally.

---

## 8. Multi-Column Constraints

```indigo
constraints {
    primary(userId, roleId)
    foreign(userId) references User.id
}
```

lower into schema IR before SQL emission.

---

## 9. Queries

Example:

```indigo
from User u
where u.age >= minAge
order u.age desc
skip 20
take 10
select u
```

Query IR should represent semantics, not textual SQL:

```text
SelectQuery
  Source: User as u
  Filter: u.age >= parameter(minAge)
  Order:
    u.age DESC
  Offset: 20
  Limit: 10
  Projection: entity(u)
```

Backends then emit SQL syntax.

---

## 10. Parameters

Function-local values used by database queries must be parameterized.

Indigo:

```indigo
func Find(minAge : int) : User[] {
    return from User u
        where u.age >= minAge
        select u
}
```

Generated SQL conceptually:

```sql
SELECT ...
FROM User AS u
WHERE u.age >= ?
```

or MySQL/backend-equivalent parameter syntax.

The runtime binds the parameter value separately.

String concatenation must not be used to inject values into generated SQL.

---

## 11. Join

Indigo:

```indigo
from Post p
join User u on p.userId == u.id
select ...
```

maps to inner join semantics.

```indigo
left join User u on ...
```

maps to left outer join semantics.

Other join kinds are deferred unless explicitly added.

---

## 12. Grouping

```indigo
from Order o
group by o.userId
having count(o.id) > 5
select {
    userId: o.userId
    count: count(o.id)
}
```

Query IR must model grouping explicitly.

---

## 13. Ordering

```indigo
order u.age desc, u.name asc
```

maps in declaration order.

Default direction, if omitted, is `asc`.

---

## 14. Pagination

```indigo
skip 20
take 10
```

maps to backend offset/limit semantics.

The backend is responsible for producing correct target syntax.

---

## 15. first / single / count / exists

### first

Returns the first row if present.

Recommended result type:

```text
T?
```

unless future strict variants are introduced.

### single

Requires exactly one row.

- zero rows => runtime error
- more than one row => runtime error

### count

Returns an integer count.

### exists

Returns `bool`.

---

## 16. Insert

```indigo
insert new User {
    name: "Alice"
}
```

or:

```indigo
insert user
```

must be lowered to an Insert IR node.

Generated/default columns are backend-resolved.

---

## 17. Update

```indigo
update User u
where u.id == id
set {
    u.name = name
}
```

must produce a parameterized update operation.

---

## 18. Delete

```indigo
delete User u
where u.id == id
```

must produce a parameterized delete operation.

---

## 19. Transactions

```indigo
transaction {
    ...
}
```

Runtime behavior:

```text
BEGIN
execute body
if success:
    COMMIT
if runtime/database error:
    ROLLBACK
if explicit rollback:
    ROLLBACK
```

Explicit `commit` is not part of v0.1.

Nested transaction behavior is not specified in v0.1 and should initially be rejected unless the connector explicitly defines safe semantics.

---

## 20. Unsupported SQL Features in v0.1

Deferred:

- CTE / WITH
- recursive CTE
- window functions
- MERGE
- stored procedures
- triggers
- GRANT / REVOKE
- roles/users
- backend-specific query hints
- raw SQL as a first-class primary language feature
