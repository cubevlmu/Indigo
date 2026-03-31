parser grammar IndigoParser;

options {
	tokenVocab = IndigoLexer;
}

// ----------------------------------------------------------------------------- 
// Compilation unit
// -----------------------------------------------------------------------------

compilationUnit: nls moduleDecl? importDecl* topLevelDecl* EOF;

moduleDecl: MODULE qualifiedName lineEnd;

importDecl: IMPORT STRING_LITERAL lineEnd;

topLevelDecl:
	attributes? (
		databaseDecl
		| structDecl
		| enumDecl
		| externDecl
		| globalVarDecl
		| globalConstDecl
		| functionDecl
	) nls;

// ----------------------------------------------------------------------------- 
// Metadata
// -----------------------------------------------------------------------------

attributes: attribute+;

attribute:
	AT IDENTIFIER (LPAREN argumentList? RPAREN)? lineEnd?;

// ----------------------------------------------------------------------------- 
// Names and types
// -----------------------------------------------------------------------------

qualifiedName: nameSegment (DOT nameSegment)*;

// Built-in keywords can still be used as qualified type/table names. This keeps names such as
// `Order` valid while preserving keyword parsing in expression and statement positions.
nameSegment: IDENTIFIER | ORDER;

typeRef: primaryType typeSuffix*;

typeSuffix: LBRACKET RBRACKET | QUESTION;

primaryType: builtinType | qualifiedName;

builtinType:
	BOOL
	| CHAR
	| INT
	| INT32
	| INT64
	| UINT
	| UINT32
	| UINT64
	| FLOAT32
	| FLOAT64
	| DECIMAL
	| STRING
	| BYTES
	| DATE
	| TIME
	| DATETIME;

// ----------------------------------------------------------------------------- 
// Struct / enum
// -----------------------------------------------------------------------------

structDecl:
	STRUCT IDENTIFIER nls LBRACE nls structFieldDecl* RBRACE;

structFieldDecl:
	attributes? IDENTIFIER COLON typeRef (EQUAL expression)? lineEnd;

enumDecl:
	ENUM IDENTIFIER (COLON enumBaseType)? nls LBRACE nls enumMemberDecl* RBRACE;

enumBaseType: INT | STRING;

enumMemberDecl: IDENTIFIER (EQUAL expression)? lineEnd;

// ----------------------------------------------------------------------------- 
// Database / schema / table 
// -----------------------------------------------------------------------------

databaseDecl:
	DATABASE IDENTIFIER nls LBRACE nls databaseMember* RBRACE;

databaseMember: attributes? (schemaDecl | tableDecl) nls;

schemaDecl:
	SCHEMA IDENTIFIER nls LBRACE nls schemaMember* RBRACE;

schemaMember: attributes? tableDecl nls;

tableDecl: TABLE IDENTIFIER nls LBRACE nls tableMember* RBRACE;

tableMember: tableFieldDecl | constraintsBlock | indexesBlock;

tableFieldDecl:
	attributes? IDENTIFIER COLON typeRef inlineFieldModifier* (
		EQUAL expression
	)? lineEnd;

inlineFieldModifier: PRIMARY | AUTO | NOTNULL | UNIQUE;

constraintsBlock:
	CONSTRAINTS nls LBRACE nls constraintDecl* RBRACE lineEnd?;

constraintDecl:
	primaryConstraint
	| foreignConstraint
	| checkConstraint;

primaryConstraint: PRIMARY LPAREN identifierList RPAREN lineEnd;

foreignConstraint:
	FOREIGN LPAREN identifierList RPAREN REFERENCES qualifiedName DOT IDENTIFIER lineEnd;

checkConstraint: CHECK LPAREN expression RPAREN lineEnd;

indexesBlock: INDEXES nls LBRACE nls indexDecl* RBRACE lineEnd?;

indexDecl:
	IDENTIFIER LPAREN identifierList RPAREN lineEnd
	| UNIQUE LPAREN identifierList RPAREN lineEnd;

// ----------------------------------------------------------------------------- 
// Externs / functions
// -----------------------------------------------------------------------------

externDecl:
	EXTERN (
		functionSignature lineEnd
		| NAMESPACE IDENTIFIER nls LBRACE nls externNamespaceFunction* RBRACE
	);

externNamespaceFunction: functionSignature lineEnd;

functionDecl: functionSignature nls block;

functionSignature:
	FUNC IDENTIFIER LPAREN parameterList? RPAREN (COLON typeRef)?;

parameterList: parameter (COMMA parameter)*;

parameter: IDENTIFIER COLON typeRef;

// ----------------------------------------------------------------------------- Variables /
// constants -----------------------------------------------------------------------------

globalVarDecl: varDecl lineEnd;

globalConstDecl: constDecl lineEnd;

varDecl: VAR IDENTIFIER (COLON typeRef)? (EQUAL expression)?;

constDecl: CONST IDENTIFIER (COLON typeRef)? EQUAL expression;

// ----------------------------------------------------------------------------- 
// Blocks / statements
// -----------------------------------------------------------------------------

block: LBRACE nls statement* RBRACE;

statement:
	varDecl lineEnd
	| constDecl lineEnd
	| ifStmt nls
	| forStmt nls
	| whileStmt nls
	| BREAK lineEnd
	| CONTINUE lineEnd
	| returnStmt
	| throwStmt
	| insertStmt
	| updateStmt
	| deleteStmt
	| transactionStmt nls
	| ROLLBACK lineEnd
	| expression lineEnd
	| NEWLINE;

returnStmt: RETURN expression? lineEnd;

throwStmt: THROW expression lineEnd;

ifStmt:
	IF expression nls block (nls ELSE IF expression nls block)* (
		nls ELSE nls block
	)?;

forStmt:
	FOR forInit? SEMICOLON expression? SEMICOLON expression? nls block;

forInit: varDecl | expression;

whileStmt: WHILE expression nls block;

// ----------------------------------------------------------------------------- 
// Database statements
// -----------------------------------------------------------------------------

insertStmt: INSERT expression lineEnd;

updateStmt:
	UPDATE qualifiedName IDENTIFIER nls (
		WHERE expression lineEnd
	)? SET nls LBRACE nls updateAssignment* RBRACE lineEnd?;

updateAssignment:
	assignableExpression assignmentOperator expression lineEnd;

deleteStmt:
	DELETE qualifiedName IDENTIFIER nls (WHERE expression)? lineEnd;

transactionStmt: TRANSACTION nls block;

// ----------------------------------------------------------------------------- 
// Query expressions
// -----------------------------------------------------------------------------

queryExpression:
	queryResultPrefix? fromClause nls joinClause* whereClause? groupByClause? havingClause?
		orderClause? skipClause? takeClause? selectClause;

queryResultPrefix: FIRST | SINGLE | COUNT | EXISTS;

fromClause: FROM qualifiedName IDENTIFIER;

joinClause: (LEFT nls? JOIN | JOIN) qualifiedName IDENTIFIER ON expression lineEnd;

whereClause: WHERE expression lineEnd;

groupByClause: GROUP BY expressionList lineEnd;

havingClause: HAVING expression lineEnd;

orderClause: ORDER orderItem (COMMA orderItem)* lineEnd;

orderItem: expression (ASC | DESC)?;

skipClause: SKIP_KW expression lineEnd;

takeClause: TAKE expression lineEnd;

selectClause: SELECT DISTINCT? projectionExpression;

projectionExpression: expression | anonymousObjectExpr;

// ----------------------------------------------------------------------------- 
// Expressions
// -----------------------------------------------------------------------------

expression: assignmentExpression;

assignmentExpression:
	assignableExpression assignmentOperator assignmentExpression
	| logicalOrExpression;

assignmentOperator:
	EQUAL
	| PLUS_EQUAL
	| MINUS_EQUAL
	| STAR_EQUAL
	| SLASH_EQUAL;

logicalOrExpression:
	logicalAndExpression (OR_OR logicalAndExpression)*;

logicalAndExpression:
	equalityExpression (AND_AND equalityExpression)*;

equalityExpression:
	relationalExpression (
		(EQUAL_EQUAL | BANG_EQUAL) relationalExpression
	)*;

relationalExpression:
	additiveExpression (
		(LESS | LESS_EQUAL | GREATER | GREATER_EQUAL) additiveExpression
	)*;

additiveExpression:
	multiplicativeExpression (
		(PLUS | MINUS) multiplicativeExpression
	)*;

multiplicativeExpression:
	prefixExpression ((STAR | SLASH | PERCENT) prefixExpression)*;

prefixExpression: (BANG | PLUS | MINUS | PLUS_PLUS | MINUS_MINUS) prefixExpression
	| postfixExpression;

postfixExpression: primaryExpression postfixPart*;

postfixPart:
	LPAREN argumentList? RPAREN
	| LBRACKET expression RBRACKET
	| DOT IDENTIFIER
	| PLUS_PLUS
	| MINUS_MINUS;

primaryExpression:
	literal
	| IDENTIFIER
	| COUNT
	| builtinType
	| NEW objectOrArrayNew
	| queryExpression
	| LPAREN nls expression nls RPAREN;

assignableExpression:
	IDENTIFIER (DOT IDENTIFIER | LBRACKET expression RBRACKET)*;

objectOrArrayNew:
	qualifiedName objectInitializer
	| qualifiedName LBRACKET expression? RBRACKET arrayInitializer?
	| builtinType LBRACKET expression? RBRACKET arrayInitializer?;

objectInitializer: LBRACE nls objectInitializerEntry* RBRACE;

objectInitializerEntry:
	IDENTIFIER COLON expression COMMA? lineEnd?;

arrayInitializer:
	LBRACE nls (expression (COMMA expression)* COMMA?)? nls RBRACE;

anonymousObjectExpr: LBRACE nls objectInitializerEntry* RBRACE;

literal:
	DECIMAL_INTEGER
	| HEX_INTEGER
	| BINARY_INTEGER
	| FLOAT_LITERAL
	| STRING_LITERAL
	| CHAR_LITERAL
	| TRUE
	| FALSE
	| NULL;

// ----------------------------------------------------------------------------- 
// Helpers
// -----------------------------------------------------------------------------

argumentList: expression (COMMA expression)*;

expressionList: expression (COMMA expression)*;

identifierList: IDENTIFIER (COMMA IDENTIFIER)*;

lineEnd: NEWLINE+;

nls: NEWLINE*;