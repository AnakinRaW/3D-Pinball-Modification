/* The grammar of a game file's conditions, values and action lines. GNU Bison generates the
   parser in expression-parser.cpp and expression-parser.h from it, which
   firmware/tools/grammar.py writes. Each rule's action writes the rule's bytecode through
   ExpressionParser. A bottom-up parser finishes a rule's operands before the rule, so the
   bytecode comes out in the order the evaluator runs it.

   The lexer in expression.cpp splits a line into the tokens below. Spaces and tabs may stand
   between any two tokens. A number is whole, and the unit s gives milliseconds, so 2s reads as
   2000 and 500ms as 500. A name is a run of letters, digits and underscores, its parts joined
   with dots, such as score, event.x or scoop.holding. and, or, not, of and the functions are no
   names.

   An action line is an assignment where its first name is followed by [, =, += or -=, or where
   it opens with of and a parenthesis, which names another player's variable. Any other
   action line names a command, such as start or scoop.eject. A command's arguments stand apart
   by spaces, each a word, a number, a name or a value in parentheses. Which argument is a word
   and which a value is set by the command. */

%require "3.8.2"
%define api.prefix {expr}
%define api.pure full
%define api.token.prefix {TOKEN_}
%define api.value.type {ExpressionValue}
%define parse.error custom
%param {ExpressionParser& p}

%code requires {
#include "game/rules/expressions/expression-compiler.h"
}

%code provides {
int exprlex(EXPRSTYPE* value, ExpressionParser& p);
void exprerror(ExpressionParser& p, const char* message);
}

%code {
// The parser's stack holds EXPRESSION_PARSE_DEPTH entries on the calling task's stack and never
// grows, so a line that nests deeper fails to compile and the parser takes nothing from the heap.
[[maybe_unused]] static void* expressionNoHeap(size_t) { return nullptr; }
[[maybe_unused]] static void expressionNoFree(void*) {}
#define YYINITDEPTH EXPRESSION_PARSE_DEPTH
#define YYMAXDEPTH EXPRESSION_PARSE_DEPTH
#define YYMALLOC expressionNoHeap
#define YYFREE expressionNoFree
}

/* The parser stops at the first syntax error, so no rule reads the count of errors Bison keeps,
   which a compiler would report as set but never used. */
%initial-action { (void)yynerrs; }

/* What the lexer gives first: the kind of line it reads. */
%token EXPRESSION_START ACTION_START

%token NUMBER NAME
%token COMMAND     /* the first word of an action line that is no assignment */
%token ARGUMENT    /* a command's argument without parentheses */
%token FUNCTION_ONE "abs"
%token FUNCTION_TWO    /* min, max and random */
%token LIST_FUNCTION   /* sum and count */
%token LIST_SEARCH "find"
%token PLAYER_OF "of"
%token OPEN "(" CLOSE ")" OPEN_INDEX "[" CLOSE_INDEX "]" COMMA ","
%token SET "=" INCREASE "+=" DECREASE "-="
%token OR "or" AND "and" NOT "not"
%token EQUAL "==" UNEQUAL "!=" LESS "<" LESS_OR_EQUAL "<=" GREATER ">" GREATER_OR_EQUAL ">="
%token PLUS "+" MINUS "-" TIMES "*" DIVIDE "/" REMAINDER "%"

/* The operators from the weakest binding to the strongest. not binds weaker than a comparison,
   so "not a == b or c" reads as "(not (a == b)) or c". Every binary operator groups from the
   left. */
%left "or"
%left "and"
%precedence "not"
%left "==" "!=" "<" "<=" ">" ">="
%left "+" "-"
%left "*" "/" "%"
%precedence NEGATE

%%

line:
    EXPRESSION_START expression
  | ACTION_START action
  ;

expression:
    expression "or" expression    { p.binary(ExpressionOp::OR); }
  | expression "and" expression   { p.binary(ExpressionOp::AND); }
  | "not" expression              { p.unary(ExpressionOp::NOT); }
  | expression "==" expression    { p.binary(ExpressionOp::EQUAL); }
  | expression "!=" expression    { p.binary(ExpressionOp::UNEQUAL); }
  | expression "<" expression     { p.binary(ExpressionOp::LESS); }
  | expression "<=" expression    { p.binary(ExpressionOp::LESS_OR_EQUAL); }
  | expression ">" expression     { p.binary(ExpressionOp::GREATER); }
  | expression ">=" expression    { p.binary(ExpressionOp::GREATER_OR_EQUAL); }
  | expression "+" expression     { p.binary(ExpressionOp::ADD); }
  | expression "-" expression     { p.binary(ExpressionOp::SUBTRACT); }
  | expression "*" expression     { p.binary(ExpressionOp::MULTIPLY); }
  | expression "/" expression     { p.binary(ExpressionOp::DIVIDE); }
  | expression "%" expression     { p.binary(ExpressionOp::REMAINDER); }
  | "-" expression %prec NEGATE   { p.unary(ExpressionOp::NEGATE); }
  | primary
  ;

/* A name reads a variable, a field of the event or a state. An index follows a list variable
   alone. A name before a name in parentheses reads a state that takes a name, such as
   completed(missions). of reads a variable of a player, counted from 1, such as of(score, 2). */
primary:
    NUMBER                          { p.constant($1); }
  | NAME                            { if (!p.name($1)) YYABORT; }
  | NAME "[" { if (!p.indexOpens($1, $$)) YYABORT; } expression "]"
                                    { if (!p.item($1, $3, $4)) YYABORT; }
  | NAME "(" NAME ")"               { if (!p.state($1, $3)) YYABORT; }
  | LIST_FUNCTION "(" NAME ")"      { if (!p.list($1, $3)) YYABORT; }
  | LIST_SEARCH "(" NAME "," expression ")"
                                    { if (!p.list($1, $3)) YYABORT; }
  | "of" "(" NAME { if (!p.playerOpens($3)) YYABORT; } "," expression ")"
                                    { p.playerItem($3); }
  | FUNCTION_ONE "(" expression ")" { p.call($1, 1); }
  | FUNCTION_TWO "(" expression "," expression ")"
                                    { p.call($1, 2); }
  | "(" expression ")"
  ;

action:
    target assignment expression          { p.store($1, $2, false); }
  | indexed_target assignment expression  { p.store($1, $2, true); }
  | player_target assignment expression   { p.storePlayer($1, $2); }
  | command
  ;

assignment: "=" | "+=" | "-=" ;

target:
    NAME                            { if (!p.target($1)) YYABORT; }
  ;

indexed_target:
    NAME "[" { if (!p.listTarget($1, $$)) YYABORT; } expression "]"
                                    { if (!p.targetIndex($1, $3, $4)) YYABORT; }
  ;

/* of names a variable of a player, counted from 1, such as of(score, 2) += 1000. */
player_target:
    "of" "(" NAME { if (!p.playerOpens($3)) YYABORT; } "," expression ")" { $$ = $3; }
  ;

command:
    COMMAND { if (!p.command($1)) YYABORT; } arguments
                                    { if (!p.endCommand()) YYABORT; }
  ;

arguments:
    %empty
  | arguments argument
  ;

argument:
    ARGUMENT                        { if (!p.bareArgument($1)) YYABORT; }
  | "(" { if (!p.valueArgument($1)) YYABORT; } expression ")"
  ;

%%

// Reports where a line stops fitting the grammar, with the tokens that could have stood there.
static int yyreport_syntax_error(const yypcontext_t* context, ExpressionParser& p) {
    yysymbol_kind_t expected[YYNTOKENS];
    const int count = yypcontext_expected_tokens(context, expected, YYNTOKENS);
    ExpressionExpected e;
    for (int i = 0; i < count; ++i) {
        switch (expected[i]) {
        case YYSYMBOL_NUMBER:
            e.value = true;
            break;
        case YYSYMBOL_NAME:
            e.name = true;
            break;
        case YYSYMBOL_COMMA:
            e.comma = true;
            break;
        case YYSYMBOL_CLOSE:
            e.close = true;
            break;
        case YYSYMBOL_CLOSE_INDEX:
            e.closeIndex = true;
            break;
        default:
            break;
        }
    }
    const yysymbol_kind_t met = yypcontext_token(context);
    e.closer = met == YYSYMBOL_CLOSE || met == YYSYMBOL_CLOSE_INDEX || met == YYSYMBOL_COMMA;
    p.syntaxError(e);
    return 0;
}

// The parser calls it once its stack is full, since every other mistake goes through
// yyreport_syntax_error() or the rules' actions.
void exprerror(ExpressionParser& p, const char*) {
    p.exhausted();
}

int exprlex(EXPRSTYPE* value, ExpressionParser& p) {
    return p.lex(*value);
}
