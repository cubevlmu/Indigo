# Verification Status — v0.4

## Implemented semantic passes

1. DeclarationCollector
2. ImportResolver
3. TypeResolver
4. SymbolBinder / local scope builder

## Pass 3 features

- BlockScope and QueryScope construction
- for-loop declaration lifetime scope
- local variable/constant symbols
- no local visibility inside its own initializer
- duplicate-local diagnostics
- parameter-shadowing rejection
- outer-local shadow warning
- identifier binding
- nominal member binding
- function/extern/builtin call-target binding
- query aliases
- LEFT JOIN aliases typed nullable
- update/delete aliases
- unique short table-name lookup
- full qualified lookup remains supported
- reference and scope side tables in SemanticContext

## Verification command

```bash
cmake -S . -B build \
  -DINDIGO_BUILD_ANTLR_FRONTEND=OFF \
  -DINDIGO_BUILD_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

## Next pass

Pass 4: TypeChecker

- expression type inference
- numeric promotion / implicit widening
- explicit conversion builtins
- assignment compatibility
- operator checking
- call argument checking
- return checking
- nullable flow narrowing foundation
- query result/projection typing
- local/global inferred types
- anonymous projection synthesized record types
