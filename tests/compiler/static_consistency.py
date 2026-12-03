#!/usr/bin/env python3
from pathlib import Path
import re
import sys

root = Path(__file__).resolve().parents[2] / "modules/compiler"
lexer = (root / "grammar/IndigoLexer.g4").read_text(encoding="utf-8")
parser = (root / "grammar/IndigoParser.g4").read_text(encoding="utf-8")

# Collect lexer token rule names (uppercase ANTLR rules).
lexer_tokens = set(re.findall(r"(?m)^([A-Z][A-Z0-9_]*)\s*:", lexer))

# Collect uppercase names referenced by parser.
parser_tokens = set(re.findall(r"\b([A-Z][A-Z0-9_]*)\b", parser))
parser_tokens.discard("EOF")

missing = sorted(parser_tokens - lexer_tokens)
if missing:
    print("Parser references lexer tokens that do not exist:")
    for x in missing:
        print(" -", x)
    raise SystemExit(1)

required_rules = [
    "compilationUnit",
    "databaseDecl",
    "schemaDecl",
    "tableDecl",
    "functionDecl",
    "queryExpression",
    "assignmentExpression",
    "primaryExpression",
]
for rule in required_rules:
    if not re.search(rf"(?m)^{re.escape(rule)}\s*:", parser):
        raise SystemExit(f"Required parser rule missing: {rule}")

required_ast_files = [
    "Node.hpp", "Common.hpp", "Arena.hpp", "Type.hpp",
    "Expr.hpp", "Stmt.hpp", "Decl.hpp", "Visitor.hpp"
]
for name in required_ast_files:
    p = root / "src/indigo/ast" / name
    if not p.exists():
        raise SystemExit(f"Missing AST file: {p}")

print(f"Lexer token rules: {len(lexer_tokens)}")
print(f"Parser token references: {len(parser_tokens)}")
print("ANTLR grammar token consistency: OK")
print("AST header set: OK")
