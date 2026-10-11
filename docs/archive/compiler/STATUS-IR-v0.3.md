# Indigo IR Status v0.3

Implemented in this revision:

- QueryExpr -> DbPlan lowering
- host SSA register capture -> DbPlan parameters
- explicit DbIR numeric/nullable conversions
- FROM / INNER JOIN / LEFT JOIN
- WHERE / GROUP BY / HAVING / ORDER / SKIP / TAKE / DISTINCT
- entity/scalar/record projections
- aggregate expression lowering
- INSERT inline-object lowering
- INSERT entity-parameter lowering with ParameterField
- UPDATE / compound UPDATE lowering
- DELETE lowering
- DbQuery / DbExec Function IR emission
- transaction database inference
- TxBegin / TxCommit / TxRollback lowering
- cross-logical-database transaction rejection
- table entity NewObject/GetField/SetField Function IR support
- stronger DbIR/Function IR validator cross-checks
- numeric common-type conversions are now recorded by TypeChecker for IR use

Deliberately not implemented yet:

- nested/correlated subquery DbIR representation
- StructIR stable field IDs / runtime struct construction
- SQL text generation
- serialized module format
- runtime interpreter

The next backend stage should start by adding correlated subplans, then implement
SQLite and MySQL SQL emission from the same DbIR.
