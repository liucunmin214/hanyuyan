#include "util/common.h"
#include "util/arena.h"
#include "util/diag.h"
#include "lexer/lexer.h"
#include "parser/parser.h"
#include <stdio.h>
#include <string.h>

static int passed = 0, failed = 0;

static AstNode **parse_str(ChArena *a, ChDiagList *d, const char *src, int *count) {
    ChVec toks;
    ch_vec_init(&toks, sizeof(Token));
    ch_lex(a, d, src, strlen(src), &toks);
    return ch_parse(a, d, toks.data, toks.len, count);
}

#define CHECK(cond, msg) do { \
    if (cond) { passed++; } \
    else { failed++; printf("失败: %s\n", msg); } \
} while (0)

static void t_function_decl(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d, "函数 加(甲: 整数, 乙: 整数) -> 整数\n  返回 甲 + 乙\n结束\n", &n);
    CHECK(n == 1, "函数声明数量");
    CHECK(decls[0]->as.decl->kind == DECL_FUNC, "声明类型为函数");
    CHECK(strcmp(decls[0]->as.decl->name, "加") == 0, "函数名为加");
    CHECK(decls[0]->as.decl->u.fn.nparams == 2, "参数数量为2");
    CHECK(decls[0]->as.decl->u.fn.ret_annot->kind == TY_INT, "返回类型整数");
    ch_arena_destroy(a);
}

static void t_var_decl(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d, "数字变量 x = 42\n", &n);
    CHECK(n == 1, "变量声明数量");
    CHECK(decls[0]->as.decl->kind == DECL_VAR, "声明类型为变量");
    CHECK(strcmp(decls[0]->as.decl->name, "x") == 0, "变量名为x");
    CHECK(decls[0]->as.decl->u.var.init->kind == EX_INT, "初值为整数");
    CHECK(decls[0]->as.decl->u.var.init->u.ival == 42, "初值为42");
    ch_arena_destroy(a);
}

static void t_const_decl(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d, "常量 PI = 3.14\n", &n);
    CHECK(n == 1, "常量声明数量");
    CHECK(decls[0]->as.decl->kind == DECL_CONST, "声明类型为常量");
    CHECK(decls[0]->as.decl->u.konst.init->kind == EX_FLOAT, "初值为小数");
    ch_arena_destroy(a);
}

static void t_if_stmt(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d,
        "函数 主()\n  如果 x > 0\n    打印 1\n  否则\n    打印 2\n  结束\n结束\n", &n);
    Decl *fn = decls[0]->as.decl;
    Stmt *blk = fn->u.fn.body;
    CHECK(blk->kind == ST_BLOCK, "函数体为块");
    Stmt *s = blk->u.block.stmts[0];
    CHECK(s->kind == ST_IF, "第一条语句为如果");
    CHECK(s->u.iff.else_b != NULL, "有否则分支");
    ch_arena_destroy(a);
}

static void t_while_stmt(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d,
        "函数 主()\n  当 i < 10\n    i = i + 1\n  结束\n结束\n", &n);
    Stmt *s = decls[0]->as.decl->u.fn.body->u.block.stmts[0];
    CHECK(s->kind == ST_WHILE, "语句为当");
    ch_arena_destroy(a);
}

static void t_for_stmt(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d,
        "函数 主()\n  对于 i = 1 到 10\n    打印 i\n  结束\n结束\n", &n);
    Stmt *s = decls[0]->as.decl->u.fn.body->u.block.stmts[0];
    CHECK(s->kind == ST_FOR, "语句为对于");
    CHECK(strcmp(s->u.forn.var, "i") == 0, "循环变量为i");
    ch_arena_destroy(a);
}

static void t_binary_ops(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d, "数字变量 x = 1 + 2 * 3 - 4 / 2\n", &n);
    Expr *e = decls[0]->as.decl->u.var.init;
    /* 1 + (2*3) - (4/2) => 减法在最外层 */
    CHECK(e->kind == EX_BINARY, "最外层为二元");
    CHECK(e->u.binary.op == TK_MINUS, "最外层运算符为减");
    ch_arena_destroy(a);
}

static void t_power_right_assoc(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d, "数字变量 x = 2 ^ 3 ^ 2\n", &n);
    Expr *e = decls[0]->as.decl->u.var.init;
    /* 右结合：2 ^ (3 ^ 2) */
    CHECK(e->kind == EX_BINARY && e->u.binary.op == TK_CARET, "最外层为幂");
    CHECK(e->u.binary.rhs->kind == EX_BINARY, "右操作数仍为幂（右结合）");
    ch_arena_destroy(a);
}

static void t_unary(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d, "数字变量 x = -5\n布尔变量 y = !真\n", &n);
    CHECK(decls[0]->as.decl->u.var.init->kind == EX_UNARY, "负号为一元");
    CHECK(decls[1]->as.decl->u.var.init->kind == EX_UNARY, "非为一元");
    ch_arena_destroy(a);
}

static void t_call(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d, "数字变量 x = 加(1, 2)\n", &n);
    Expr *e = decls[0]->as.decl->u.var.init;
    CHECK(e->kind == EX_CALL, "表达式为调用");
    CHECK(e->u.call.nargs == 2, "参数数量为2");
    ch_arena_destroy(a);
}

static void t_list_literal(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d, "列表变量 x = [1, 2, 3]\n", &n);
    Expr *e = decls[0]->as.decl->u.var.init;
    CHECK(e->kind == EX_LIST, "表达式为列表");
    CHECK(e->u.list.count == 3, "列表长度为3");
    ch_arena_destroy(a);
}

static void t_index(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d, "数字变量 x = arr[0]\n", &n);
    Expr *e = decls[0]->as.decl->u.var.init;
    CHECK(e->kind == EX_INDEX, "表达式为索引");
    ch_arena_destroy(a);
}

static void t_string(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d, "字符变量 x = \"你好\"\n", &n);
    Expr *e = decls[0]->as.decl->u.var.init;
    CHECK(e->kind == EX_STRING, "表达式为文字");
    CHECK(strcmp(e->u.sval, "你好") == 0, "文字内容为你好");
    ch_arena_destroy(a);
}

static void t_return(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d,
        "函数 f() -> 整数\n  返回 42\n结束\n", &n);
    Stmt *s = decls[0]->as.decl->u.fn.body->u.block.stmts[0];
    CHECK(s->kind == ST_RETURN, "语句为返回");
    CHECK(s->u.ret.value->kind == EX_INT, "返回值为整数");
    ch_arena_destroy(a);
}

static void t_break_continue(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d,
        "函数 f()\n  当 真\n    跳出\n    继续\n  结束\n结束\n", &n);
    Stmt *blk = decls[0]->as.decl->u.fn.body;
    Stmt *wh = blk->u.block.stmts[0];
    Stmt *body = wh->u.whil.body;
    CHECK(body->u.block.stmts[0]->kind == ST_BREAK, "跳出");
    CHECK(body->u.block.stmts[1]->kind == ST_CONTINUE, "继续");
    ch_arena_destroy(a);
}

static void t_print(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d,
        "函数 f()\n  打印 123\n结束\n", &n);
    Stmt *s = decls[0]->as.decl->u.fn.body->u.block.stmts[0];
    CHECK(s->kind == ST_PRINT, "语句为打印");
    ch_arena_destroy(a);
}

static void t_var_with_type(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d, "数字变量 x = 1\n", &n);
    CHECK(decls[0]->as.decl->u.var.annot != NULL, "有类型标注");
    CHECK(decls[0]->as.decl->u.var.annot->kind == TY_INT, "类型为整数");
    ch_arena_destroy(a);
}

static void t_variadic(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d,
        "函数 求和(...) -> 整数\n  返回 0\n结束\n", &n);
    CHECK(decls[0]->as.decl->u.fn.is_variadic, "函数为可变参数");
    ch_arena_destroy(a);
}

static void t_nested_if(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d,
        "函数 f()\n  如果 a\n    如果 b\n      打印 1\n    结束\n  结束\n结束\n", &n);
    Stmt *outer = decls[0]->as.decl->u.fn.body->u.block.stmts[0];
    CHECK(outer->kind == ST_IF, "外层如果");
    Stmt *inner = outer->u.iff.then_b->u.block.stmts[0];
    CHECK(inner->kind == ST_IF, "内层如果");
    ch_arena_destroy(a);
}

static void t_error_recovery(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    /* 第一行有语法错误，第二行应能恢复解析 */
    AstNode **decls = parse_str(a, &d,
        "函数 f()\n  = = =\n  打印 1\n结束\n", &n);
    (void)decls;
    CHECK(ch_diag_error_count(&d) > 0, "有语法错误");
    CHECK(n == 1, "错误恢复后仍得到1个声明");
    ch_arena_destroy(a);
}

static void t_fullwidth_punct(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    /* 中文逗号、句号 */
    AstNode **decls = parse_str(a, &d,
        "函数 加（甲：整数，乙：整数）-> 整数\n  返回 甲 + 乙。\n结束\n", &n);
    CHECK(n == 1, "全角标点解析成功");
    CHECK(decls[0]->as.decl->u.fn.nparams == 2, "参数数量2");
    ch_arena_destroy(a);
}

static void t_assignment_stmt(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d,
        "函数 f()\n  x = 10\n结束\n", &n);
    Stmt *s = decls[0]->as.decl->u.fn.body->u.block.stmts[0];
    CHECK(s->kind == ST_ASSIGN, "赋值语句");
    ch_arena_destroy(a);
}

static void t_if_indent_style(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    /* 新式缩进块：无「结束」，否则由缩进回退触发 */
    AstNode **decls = parse_str(a, &d,
        "函数 f()\n  如果 a\n    打印 1\n  否则\n    打印 2\n", &n);
    CHECK(ch_diag_error_count(&d) == 0, "缩进块无错误");
    Stmt *s = decls[0]->as.decl->u.fn.body->u.block.stmts[0];
    CHECK(s->kind == ST_IF, "缩进式如果");
    CHECK(s->u.iff.else_b != NULL, "缩进式否则分支");
    CHECK(s->u.iff.then_b->u.block.stmts[0]->kind == ST_PRINT, "缩进式分支内容");
    ch_arena_destroy(a);
}

static void t_while_for_indent_style(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d,
        "函数 f()\n  当 i < 3\n    i = i + 1\n  对于 j = 1 到 3\n    打印 j\n", &n);
    CHECK(ch_diag_error_count(&d) == 0, "缩进当/对于无错误");
    Stmt *blk = decls[0]->as.decl->u.fn.body;
    CHECK(blk->u.block.stmts[0]->kind == ST_WHILE, "缩进式当");
    CHECK(blk->u.block.stmts[1]->kind == ST_FOR, "缩进式对于");
    ch_arena_destroy(a);
}

static void t_interp_string(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    /* "你好，{名字}" → 字面段 + 转文字(名字) 左结合相加 */
    AstNode **decls = parse_str(a, &d, "字符变量 s = \"你好，{名字}\"\n", &n);
    CHECK(ch_diag_error_count(&d) == 0, "插值解析无错误");
    Expr *e = decls[0]->as.decl->u.var.init;
    CHECK(e->kind == EX_BINARY && e->u.binary.op == TK_PLUS, "插值为拼接链");
    CHECK(e->u.binary.lhs->kind == EX_STRING, "左段为字面");
    CHECK(strcmp(e->u.binary.lhs->u.sval, "你好，") == 0, "字面段内容");
    CHECK(e->u.binary.rhs->kind == EX_CALL, "插值为转文字调用");
    CHECK(e->u.binary.rhs->u.call.callee->kind == EX_IDENT &&
          strcmp(e->u.binary.rhs->u.call.callee->u.sval, "转文字") == 0, "调用转文字");
    ch_arena_destroy(a);
}

static void t_interp_tail_segment(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    /* "值={x}。" → 转文字(x) + "." 两段 */
    AstNode **decls = parse_str(a, &d, "字符变量 s = \"值={x}。\"\n", &n);
    CHECK(ch_diag_error_count(&d) == 0, "带尾段插值无错误");
    Expr *e = decls[0]->as.decl->u.var.init;
    CHECK(e->kind == EX_BINARY && e->u.binary.op == TK_PLUS, "尾段拼接");
    /* 左结合：(值 + 转文字(x)) + "。" */
    CHECK(e->u.binary.lhs->kind == EX_BINARY &&
          e->u.binary.lhs->u.binary.rhs->kind == EX_CALL, "左侧为转文字调用");
    CHECK(e->u.binary.rhs->kind == EX_STRING &&
          strcmp(e->u.binary.rhs->u.sval, "。") == 0, "尾段字面内容");
    ch_arena_destroy(a);
}

static void t_interp_escape(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    /* {{}} 转义为普通文字，不产生插值 */
    AstNode **decls = parse_str(a, &d, "字符变量 s = \"{{x}}\"\n", &n);
    CHECK(ch_diag_error_count(&d) == 0, "转义无错误");
    Expr *e = decls[0]->as.decl->u.var.init;
    CHECK(e->kind == EX_STRING, "转义后为普通文字");
    CHECK(strcmp(e->u.sval, "{x}") == 0, "转义内容为 {x}");
    ch_arena_destroy(a);
}

static void t_varref_expr(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d, "数字变量 b = 【a】 + 1\n", &n);
    CHECK(ch_diag_error_count(&d) == 0, "变量引用表达式无错误");
    Expr *e = decls[0]->as.decl->u.var.init;
    CHECK(e->kind == EX_BINARY && e->u.binary.lhs->kind == EX_IDENT,
          "变量引用参与运算");
    CHECK(strcmp(e->u.binary.lhs->u.sval, "a") == 0, "变量引用名称");
    ch_arena_destroy(a);
}

static void t_varref_assignment(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d,
        "函数 f()\n  【a】 = 2\n结束\n", &n);
    CHECK(ch_diag_error_count(&d) == 0, "变量引用赋值无错误");
    Stmt *s = decls[0]->as.decl->u.fn.body->u.block.stmts[0];
    CHECK(s->kind == ST_ASSIGN && s->u.assign.target->kind == EX_IDENT,
          "变量引用可作为赋值目标");
    ch_arena_destroy(a);
}

static void t_print_multiple_items(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d,
        "函数 f()\n  打印 \"变量a:\" 【a】\"123\"\n结束\n", &n);
    CHECK(ch_diag_error_count(&d) == 0, "连续多项打印无错误");
    Stmt *s = decls[0]->as.decl->u.fn.body->u.block.stmts[0];
    CHECK(s->kind == ST_PRINT, "多项打印语句");
    Expr *e = s->u.prnt.expr;
    CHECK(e->kind == EX_BINARY && e->u.binary.op == TK_PLUS,
          "多项打印降为拼接");
    CHECK(e->u.binary.rhs->kind == EX_STRING &&
          strcmp(e->u.binary.rhs->u.sval, "123") == 0,
          "最后一个输出项");
    ch_arena_destroy(a);
}

static void t_varref_postfix(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d,
        "数字变量 x = 列表[【下标】]\n数字变量 y = 函数值(【参数】)\n", &n);
    (void)decls;
    CHECK(ch_diag_error_count(&d) == 0, "变量引用可用于索引和参数");
    ch_arena_destroy(a);
}

static void t_indent_dict_in_interp(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    /* 插值内的字典字面量：内层 } 不应终止插值 */
    AstNode **decls = parse_str(a, &d,
        "字符变量 s = \"名字={ {k: 1}.k }\"\n", &n);
    (void)decls;
    CHECK(ch_diag_error_count(&d) == 0, "插值内字典无错误");
    ch_arena_destroy(a);
}

static void t_window_stmt(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d,
        "窗口 类型1 样式3 选项类型1 标题\"提示\" 窗口内容\"你好\"\n", &n);
    CHECK(ch_diag_error_count(&d) == 0, "窗口语句无错误");
    Stmt *s = decls[0]->as.decl->u.stmt;
    CHECK(s->kind == ST_EXPR, "无分支窗口降糖为表达式语句");
    Expr *call = s->u.expr.expr;
    CHECK(call->kind == EX_CALL && call->u.call.nargs == 5, "降糖为五参调用");
    CHECK(call->u.call.callee->kind == EX_IDENT &&
          strcmp(call->u.call.callee->u.sval, "弹出窗口") == 0,
          "调用目标为内置函数");
    CHECK(call->u.call.args[0]->kind == EX_INT &&
          call->u.call.args[0]->u.ival == 1, "类型实参");
    CHECK(call->u.call.args[1]->u.ival == 3, "样式实参");
    CHECK(call->u.call.args[2]->u.ival == 1, "选项类型实参");
    CHECK(call->u.call.args[3]->kind == EX_STRING &&
          strcmp(call->u.call.args[3]->u.sval, "提示") == 0, "标题字符串");
    CHECK(strcmp(call->u.call.args[4]->u.sval, "你好") == 0, "窗口内容字符串");
    ch_arena_destroy(a);
}

static void t_window_branch(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d,
        "窗口 类型3 样式2 选项类型3 标题\"确认\" 窗口内容\"继续吗\"\n"
        "    如果 按下\"是\"\n        打印 \"是\"\n"
        "    如果 按下\"否\"\n        打印 \"否\"\n", &n);
    CHECK(ch_diag_error_count(&d) == 0, "窗口分支块无错误");
    Stmt *s = decls[0]->as.decl->u.stmt;
    CHECK(s->kind == ST_BLOCK && s->u.block.count == 3,
          "分支窗口降糖为语句块（临时变量 + 两个按下分支）");
    Stmt *var = s->u.block.stmts[0];
    CHECK(var->kind == ST_VAR && var->u.var.init &&
          var->u.var.init->kind == EX_CALL, "临时变量接住按钮结果");
    Stmt *if1 = s->u.block.stmts[1];
    CHECK(if1->kind == ST_IF, "按下分支为如果语句");
    Expr *cond = if1->u.iff.cond;
    CHECK(cond->kind == EX_BINARY && cond->u.binary.op == TK_EQ,
          "按下条件为相等比较");
    CHECK(cond->u.binary.rhs->kind == EX_INT &&
          cond->u.binary.rhs->u.ival == 6, "按下\"是\"映射按钮编号 6");
    CHECK(cond->u.binary.lhs->kind == EX_IDENT &&
          strcmp(cond->u.binary.lhs->u.sval, var->u.var.name) == 0,
          "条件引用临时结果变量");
    Stmt *if2 = s->u.block.stmts[2];
    CHECK(if2->kind == ST_IF && if2->u.iff.cond->u.binary.rhs->u.ival == 7,
          "按下\"否\"映射按钮编号 7");
    ch_arena_destroy(a);
}

static void t_typed_var_decls(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d,
        "数字变量 a\n小数变量 b\n字符变量 c\n字母变量 d\n布尔变量 e\n列表变量 f\n字典变量 g\n", &n);
    CHECK(ch_diag_error_count(&d) == 0, "七种定义词无初值声明无错误");
    CHECK(n == 7, "声明数量为 7");
    CHECK(decls[0]->as.decl->u.var.annot->kind == TY_INT, "数字变量标注整数");
    CHECK(decls[1]->as.decl->u.var.annot->kind == TY_FLOAT, "小数变量标注小数");
    CHECK(decls[2]->as.decl->u.var.annot->kind == TY_STRING, "字符变量标注文字");
    CHECK(decls[3]->as.decl->u.var.annot->kind == TY_STRING, "字母变量标注文字");
    CHECK(decls[4]->as.decl->u.var.annot->kind == TY_BOOL, "布尔变量标注布尔");
    CHECK(decls[5]->as.decl->u.var.annot->kind == TY_LIST, "列表变量标注列表");
    CHECK(decls[6]->as.decl->u.var.annot->kind == TY_DICT, "字典变量标注字典");
    CHECK(decls[0]->as.decl->u.var.init->kind == EX_INT &&
          decls[0]->as.decl->u.var.init->u.ival == 0, "数字变量默认初值 0");
    CHECK(decls[1]->as.decl->u.var.init->kind == EX_FLOAT, "小数变量默认初值 0.0");
    CHECK(decls[2]->as.decl->u.var.init->kind == EX_STRING, "字符变量默认空文字");
    CHECK(decls[4]->as.decl->u.var.init->kind == EX_BOOL, "布尔变量默认假");
    CHECK(decls[5]->as.decl->u.var.init->kind == EX_CALL, "列表变量默认初值列表创建()");
    CHECK(decls[6]->as.decl->u.var.init->kind == EX_CALL, "字典变量默认初值字典创建()");
    ch_arena_destroy(a);
}

static void t_input_stmt(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d,
        "数字变量 甲\n输入 【甲】\n字符变量 名字\n输入 名字\n字母变量 代号\n输入 【代号】\n小数变量 分数\n输入 【分数】\n", &n);
    CHECK(ch_diag_error_count(&d) == 0, "输入语句无错误");
    Stmt *s1 = decls[1]->as.decl->u.stmt;
    CHECK(s1->kind == ST_ASSIGN, "输入降糖为赋值");
    CHECK(s1->u.assign.value->kind == EX_CALL, "输入降糖为函数调用");
    CHECK(strcmp(s1->u.assign.value->u.call.callee->u.sval, "读整数") == 0,
          "数字变量输入分派读整数");
    Stmt *s3 = decls[3]->as.decl->u.stmt;
    CHECK(s3->kind == ST_ASSIGN, "输入名字（无括号）降糖为赋值");
    CHECK(strcmp(s3->u.assign.value->u.call.callee->u.sval, "读文字") == 0,
          "字符变量输入分派读文字");
    Stmt *s5 = decls[5]->as.decl->u.stmt;
    CHECK(strcmp(s5->u.assign.value->u.call.callee->u.sval, "读字母") == 0,
          "字母变量输入分派读字母");
    Stmt *s7 = decls[7]->as.decl->u.stmt;
    CHECK(strcmp(s7->u.assign.value->u.call.callee->u.sval, "读小数") == 0,
          "小数变量输入分派读小数");
    ch_arena_destroy(a);
}

static void t_var_deprecated(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d, "变量 x = 1\n", &n);
    (void)decls;
    CHECK(ch_diag_error_count(&d) >= 1, "旧「变量」定义报废弃错误");
    ch_arena_destroy(a);
}

static void t_funcvar_requires_init(void) {
    ChArena *a = ch_arena_new();
    ChDiagList d; ch_diag_init(&d, a);
    int n = 0;
    AstNode **decls = parse_str(a, &d, "函数变量 算子 = 翻倍\n", &n);
    CHECK(ch_diag_error_count(&d) == 0, "函数变量带初值无错误");
    CHECK(decls[0]->as.decl->u.var.annot->kind == TY_FUNC, "函数变量标注函数类型");
    CHECK(decls[0]->as.decl->u.var.init->kind == EX_IDENT, "函数变量初值为标识符");
    ch_arena_destroy(a);
}

int main(void) {
    t_function_decl();
    t_var_decl();
    t_const_decl();
    t_if_stmt();
    t_while_stmt();
    t_for_stmt();
    t_binary_ops();
    t_power_right_assoc();
    t_unary();
    t_call();
    t_list_literal();
    t_index();
    t_string();
    t_return();
    t_break_continue();
    t_print();
    t_var_with_type();
    t_variadic();
    t_nested_if();
    t_error_recovery();
    t_fullwidth_punct();
    t_assignment_stmt();
    t_if_indent_style();
    t_while_for_indent_style();
    t_interp_string();
    t_interp_tail_segment();
    t_interp_escape();
    t_indent_dict_in_interp();
    t_varref_expr();
    t_varref_assignment();
    t_print_multiple_items();
    t_varref_postfix();
    t_window_stmt();
    t_window_branch();
    t_typed_var_decls();
    t_input_stmt();
    t_var_deprecated();
    t_funcvar_requires_init();
    printf("解析器测试：通过 %d 例，失败 %d 例\n", passed, failed);
    return failed > 0 ? 1 : 0;
}
