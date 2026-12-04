#include "parser/parser.h"
#include "lexer/token.h"
#include "util/arena.h"
#include <string.h>
#include <stdio.h>
#include <stdarg.h>

/* 递归下降解析器。优先级（低→高）：
 *   assignment -> or -> and -> equality -> relational
 *   -> additive -> multiplicative -> power(右结合) -> unary -> postfix -> primary
 */

typedef struct {
    ChArena     *arena;
    ChDiagList  *diags;
    const Token *tokens;
    size_t       pos;
    size_t       ntokens;
    const char  *win_result;   /* 当前窗口分支的临时变量名，NULL 表示不在窗口块内 */
    int          win_counter;  /* 窗口临时变量计数器 */
    ChVec        vartypes;     /* PVarKind：定义词声明的变量类别（输入语句分派用） */
} Parser;

/* 变量定义词类别 */
enum {
    VK_NONE = 0,
    VK_NUM,     /* 数字变量（整数） */
    VK_FLOAT,   /* 小数变量 */
    VK_STR,     /* 字符变量（任意文字） */
    VK_ALPHA,   /* 字母变量（纯英文字母） */
    VK_BOOL,    /* 布尔变量 */
    VK_LIST,    /* 列表变量 */
    VK_DICT,    /* 字典变量 */
    VK_FUNC     /* 函数变量 */
};

typedef struct { const char *name; int kind; } PVarKind;

/* ---------- 工具 ---------- */

static const Token *peek(Parser *p) {
    return &p->tokens[p->pos < p->ntokens ? p->pos : p->ntokens - 1];
}
static void advance(Parser *p) { if (p->pos < p->ntokens) p->pos++; }

static bool check(Parser *p, TokenKind k) { return peek(p)->kind == k; }

static bool match(Parser *p, TokenKind k) {
    if (check(p, k)) { advance(p); return true; }
    return false;
}

static const Token *expect(Parser *p, TokenKind k, const char *what) {
    const Token *t = peek(p);
    if (t->kind != k) {
        ch_diag_add(p->diags, true, t->line, t->col,
                    "期望 %s，实际为 %s", what, ch_token_kind_name(t->kind));
    } else {
        advance(p);
    }
    return t;
}

/* 跳过换行记号（语句分隔符） */
static void skip_newlines(Parser *p) {
    while (check(p, TK_NEWLINE)) advance(p);
}

/* 错误恢复：跳到下一条语句边界（换行/缩进变化/结束/否则/EOF） */
static void sync_stmt(Parser *p) {
    while (!check(p, TK_EOF) && !check(p, TK_NEWLINE) && !check(p, TK_KW_END) &&
           !check(p, TK_KW_ELSE) && !check(p, TK_INDENT) && !check(p, TK_DEDENT))
        advance(p);
    if (check(p, TK_NEWLINE)) advance(p);
}

static void err(Parser *p, int line, int col, const char *fmt, ...) {
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    ch_diag_add(p->diags, true, line, col, "%s", buf);
}

/* ---------- 变量定义词与输入语句 ---------- */

static Expr *parse_expr(Parser *p);

/* 登记「定义词声明的变量 -> 类别」（同名后者覆盖前者；函数体解析结束由调用方截断） */
static void var_kind_set(Parser *p, const char *name, int kind) {
    for (size_t i = 0; i < p->vartypes.len; i++) {
        PVarKind *v = &CH_VEC_AT(p->vartypes, PVarKind, i);
        if (strcmp(v->name, name) == 0) { v->kind = kind; return; }
    }
    PVarKind *v = CH_VEC_PUSH(p->vartypes, PVarKind);
    v->name = ch_arena_strdup(p->arena, name);
    v->kind = kind;
}

/* 查询变量的定义词类别；未声明返回 VK_NONE */
static int var_kind_get(Parser *p, const char *name) {
    for (size_t i = p->vartypes.len; i > 0; i--) {
        PVarKind *v = &CH_VEC_AT(p->vartypes, PVarKind, i - 1);
        if (strcmp(v->name, name) == 0) return v->kind;
    }
    return VK_NONE;
}

/* 构造简单类型标注（复用 parse_type 的手工构造方式） */
static ChType *kind_annot(Parser *p, int kind) {
    int ty;
    switch (kind) {
    case VK_NUM:   ty = TY_INT;    break;
    case VK_FLOAT: ty = TY_FLOAT;  break;
    case VK_STR:
    case VK_ALPHA: ty = TY_STRING; break;
    case VK_BOOL:  ty = TY_BOOL;   break;
    case VK_LIST:  ty = TY_LIST;   break;
    case VK_DICT:  ty = TY_DICT;   break;
    case VK_FUNC:  ty = TY_FUNC;   break;
    default:       return NULL;
    }
    ChType *t = ch_arena_alloc(p->arena, sizeof(ChType));
    memset(t, 0, sizeof(*t));
    t->kind = (TypeKind)ty;
    return t;
}

/* 定义词的默认初值（函数变量无默认，须写初值） */
static Expr *kind_default_init(Parser *p, int kind, int line, int col) {
    Expr *callee;
    switch (kind) {
    case VK_NUM:   return ch_ast_int(p->arena, line, col, 0);
    case VK_FLOAT: return ch_ast_float(p->arena, line, col, 0.0);
    case VK_STR:
    case VK_ALPHA: return ch_ast_string(p->arena, line, col, "");
    case VK_BOOL:  return ch_ast_bool(p->arena, line, col, false);
    case VK_LIST:
        callee = ch_ast_ident(p->arena, line, col, "列表创建");
        return ch_ast_call(p->arena, line, col, callee, NULL, 0);
    case VK_DICT:
        callee = ch_ast_ident(p->arena, line, col, "字典创建");
        return ch_ast_call(p->arena, line, col, callee, NULL, 0);
    default:       return NULL;
    }
}

/* 解析「定义词 名字 [= 初值]」，返回填好的名字/标注/初值（stmt 与 decl 共用）。
 * 定义词已由调用方 advance。 */
static void parse_typed_var(Parser *p, int kind, int line, int col,
                            const char **out_name, ChType **out_annot, Expr **out_init) {
    const Token *name = expect(p, TK_IDENT, "变量名");
    Expr *init = NULL;
    if (match(p, TK_ASSIGN)) init = parse_expr(p);
    if (!init) {
        init = kind_default_init(p, kind, line, col);
        if (!init) {
            err(p, line, col, "函数变量定义必须带初值，如：函数变量 算子 = 翻倍");
            init = ch_ast_nil(p->arena, line, col);
        }
    }
    skip_newlines(p);
    match(p, TK_SEMI);
    if (name->text) var_kind_set(p, name->text, kind);
    *out_name = name->text;
    *out_annot = kind_annot(p, kind);
    *out_init = init;
}

/* 「变量 / 令」定义已废弃的统一提示 */
static void err_var_deprecated(Parser *p, int line, int col) {
    err(p, line, col,
        "「变量」定义已废弃，请改用：数字变量 / 小数变量 / 字符变量 / "
        "字母变量 / 布尔变量 / 列表变量 / 字典变量 / 函数变量");
}

/* ---------- 类型标注解析 ---------- */
/* 类型名：整数 / 小数 / 文字 / 空 / 列表 / 列表<类型> */
static ChType *parse_type(Parser *p) {
    const Token *t = peek(p);
    /* 「函数」是关键字，作为类型名时直接接受 */
    if (t->kind == TK_KW_FN) {
        advance(p);
        ChType *ty = ch_arena_alloc(p->arena, sizeof(ChType));
        memset(ty, 0, sizeof(*ty));
        ty->kind = TY_FUNC;
        return ty;
    }
    if (t->kind != TK_IDENT) {
        err(p, t->line, t->col, "期望类型名");
        return NULL;
    }
    const char *name = t->text;
    advance(p);
    ChType *ty = ch_arena_alloc(p->arena, sizeof(ChType));
    memset(ty, 0, sizeof(*ty));
    if (strcmp(name, "整数") == 0) ty->kind = TY_INT;
    else if (strcmp(name, "小数") == 0) ty->kind = TY_FLOAT;
    else if (strcmp(name, "文字") == 0) ty->kind = TY_STRING;
    else if (strcmp(name, "空") == 0) ty->kind = TY_VOID;
    else if (strcmp(name, "布尔") == 0) ty->kind = TY_BOOL;
    else if (strcmp(name, "字典") == 0) ty->kind = TY_DICT;
    else if (strcmp(name, "函数") == 0) ty->kind = TY_FUNC;
    else if (strcmp(name, "列表") == 0) {
        ty->kind = TY_LIST;
        /* 可选 <元素类型> */
        if (match(p, TK_LT)) {
            ty->elem = parse_type(p);
            expect(p, TK_GT, "'>'");
        }
    } else {
        err(p, t->line, t->col, "未知类型 '%s'", name);
        ty->kind = TY_ERROR;
    }
    return ty;
}

/* ---------- 前向声明 ---------- */
static Expr *parse_expr(Parser *p);
static Stmt *parse_stmt(Parser *p);
static Stmt *parse_block(Parser *p, bool *indent_style);

/* 从当前 '(' 起扫描到配对的 ')'，若其后是 '=>' 则按匿名函数解析 */
static bool is_lambda_ahead(Parser *p) {
    if (!check(p, TK_LPAREN)) return false;
    size_t i = p->pos;
    int depth = 0;
    for (; i < p->ntokens; i++) {
        TokenKind k = p->tokens[i].kind;
        if (k == TK_LPAREN) depth++;
        else if (k == TK_RPAREN) { depth--; if (depth == 0) break; }
        else if (k == TK_EOF) break;
    }
    return i < p->ntokens && depth == 0 && i + 1 < p->ntokens &&
           p->tokens[i + 1].kind == TK_FATARROW;
}

/* 匿名函数：(参数[:类型], ...) => 表达式 */
static Expr *parse_lambda(Parser *p) {
    const Token *t = peek(p);   /* '(' */
    int line = t->line, col = t->col;
    advance(p);
    ChVec params;
    ch_vec_init(&params, sizeof(Param));
    skip_newlines(p);
    if (!check(p, TK_RPAREN)) {
        do {
            skip_newlines(p);
            const Token *pn = expect(p, TK_IDENT, "参数名");
            ChType *pa = NULL;
            if (match(p, TK_COLON)) pa = parse_type(p);
            Param *slot = ch_vec_push(&params);
            slot->name = pn->text;
            slot->type_annot = pa;
            slot->default_val = NULL;
            skip_newlines(p);
        } while (match(p, TK_COMMA));
    }
    skip_newlines(p);
    expect(p, TK_RPAREN, "')'");
    expect(p, TK_FATARROW, "'=>'");
    Expr *body = parse_expr(p);
    int pc = (int)params.len;
    Param *parr = ch_arena_alloc(p->arena, (size_t)(pc ? pc : 1) * sizeof(Param));
    if (pc) memcpy(parr, params.data, (size_t)pc * sizeof(Param));
    ch_vec_free(&params);
    return ch_ast_lambda(p->arena, line, col, parr, pc, body);
}

/* 把输出项转换为文字；普通文字字面量无需再包一层调用。 */
static Expr *to_text_expr(Parser *p, Expr *e, int line, int col) {
    if (e && e->kind == EX_STRING) return e;
    Expr *callee = ch_ast_ident(p->arena, line, col, "转文字");
    Expr **args = ch_arena_alloc(p->arena, sizeof(Expr *));
    args[0] = e;
    return ch_ast_call(p->arena, line, col, callee, args, 1);
}

/* ---------- 插值文字降糖 ---------- */
/* "你好，{名字}" → 字面段 + 转文字(名字) + ... 的左结合 + 链。
 * 词法器保证记号序列：TK_ISTRING (TK_LBRACE 表达式 TK_RBRACE TK_ISTRING)* */
static Expr *parse_interp_string(Parser *p) {
    const Token *t = peek(p);
    int line = t->line, col = t->col;
    Expr *acc = NULL;
    const char *cur = t->sval ? t->sval : "";
    advance(p);
    while (check(p, TK_LBRACE)) {
        /* 先并入字面段 */
        if (cur[0] != '\0') {
            Expr *lit = ch_ast_string(p->arena, line, col, cur);
            acc = acc ? ch_ast_binary(p->arena, line, col, TK_PLUS, acc, lit) : lit;
        }
        advance(p); /* { */
        Expr *e = parse_expr(p);
        expect(p, TK_RBRACE, "'}'（插值表达式结束）");
        /* 非文字值自动转文字：转文字(表达式) */
        Expr *call = to_text_expr(p, e, line, col);
        acc = acc ? ch_ast_binary(p->arena, line, col, TK_PLUS, acc, call) : call;
        /* 下一字面段（词法器保证存在，可能为空段） */
        if (check(p, TK_ISTRING)) {
            cur = peek(p)->sval ? peek(p)->sval : "";
            advance(p);
        } else {
            cur = "";
        }
    }
    /* 收尾字面段 */
    if (cur[0] != '\0') {
        Expr *lit = ch_ast_string(p->arena, line, col, cur);
        acc = acc ? ch_ast_binary(p->arena, line, col, TK_PLUS, acc, lit) : lit;
    }
    if (!acc) acc = ch_ast_string(p->arena, line, col, "");
    return acc;
}

/* ---------- 主表达式 ---------- */
static Expr *parse_primary(Parser *p) {
    const Token *t = peek(p);
    int line = t->line, col = t->col;
    switch (t->kind) {
    case TK_INT:    advance(p); return ch_ast_int(p->arena, line, col, t->ival);
    case TK_FLOAT:  advance(p); return ch_ast_float(p->arena, line, col, t->fval);
    case TK_STRING: advance(p); return ch_ast_string(p->arena, line, col, t->sval);
    case TK_ISTRING: return parse_interp_string(p);
    case TK_KW_TRUE:  advance(p); return ch_ast_bool(p->arena, line, col, true);
    case TK_KW_FALSE: advance(p); return ch_ast_bool(p->arena, line, col, false);
    case TK_KW_NIL: advance(p); return ch_ast_nil(p->arena, line, col);
    case TK_IDENT:
    case TK_VARREF: {
        advance(p);
        return ch_ast_ident(p->arena, line, col, t->text);
    }
    case TK_LPAREN: {
        if (is_lambda_ahead(p)) return parse_lambda(p);
        advance(p);
        Expr *e = parse_expr(p);
        expect(p, TK_RPAREN, "')'");
        return ch_ast_group(p->arena, line, col, e);
    }
    case TK_LBRACE: {
        /* 字典字面量 {键: 值, ...}；键为标识符或文字 */
        advance(p);
        ChVec keys, vals;
        ch_vec_init(&keys, sizeof(const char *));
        ch_vec_init(&vals, sizeof(Expr *));
        skip_newlines(p);
        if (!check(p, TK_RBRACE)) {
            do {
                skip_newlines(p);
                const Token *k = peek(p);
                const char **ks = ch_vec_push(&keys);
                if (k->kind == TK_IDENT) { *ks = k->text; advance(p); }
                else if (k->kind == TK_STRING) { *ks = k->sval; advance(p); }
                else if (k->kind == TK_ISTRING) {
                    err(p, k->line, k->col, "字典键不支持插值（键必须是固定的文字）");
                    *ks = "";
                    advance(p);
                }
                else {
                    err(p, k->line, k->col, "字典键应为标识符或文字");
                    *ks = "";
                    advance(p);
                }
                expect(p, TK_COLON, "':'");
                skip_newlines(p);
                Expr *v = parse_expr(p);
                Expr **vs = ch_vec_push(&vals);
                *vs = v;
                skip_newlines(p);
            } while (match(p, TK_COMMA));
        }
        skip_newlines(p);
        expect(p, TK_RBRACE, "'}'");
        int n = (int)vals.len;
        const char **ka = ch_arena_alloc(p->arena, (size_t)(n ? n : 1) * sizeof(const char *));
        Expr **va = ch_arena_alloc(p->arena, (size_t)(n ? n : 1) * sizeof(Expr *));
        memcpy(ka, keys.data, (size_t)n * sizeof(const char *));
        memcpy(va, vals.data, (size_t)n * sizeof(Expr *));
        ch_vec_free(&keys);
        ch_vec_free(&vals);
        return ch_ast_dict(p->arena, line, col, ka, va, n);
    }
    case TK_LBRACKET: {
        /* 列表字面量 */
        advance(p);
        ChVec items;
        ch_vec_init(&items, sizeof(Expr*));
        skip_newlines(p);
        if (!check(p, TK_RBRACKET)) {
            do {
                skip_newlines(p);
                Expr *e = parse_expr(p);
                Expr **slot = ch_vec_push(&items);
                *slot = e;
                skip_newlines(p);
            } while (match(p, TK_COMMA));
        }
        skip_newlines(p);
        expect(p, TK_RBRACKET, "']'");
        int ic = (int)items.len;
        Expr **arr = ch_arena_alloc(p->arena, ic * sizeof(Expr*));
        memcpy(arr, items.data, ic * sizeof(Expr*));
        ch_vec_free(&items);
        return ch_ast_list(p->arena, line, col, arr, ic);
    }
    default:
        err(p, line, col, "意外的记号 %s", ch_token_kind_name(t->kind));
        advance(p);
        return ch_ast_nil(p->arena, line, col);
    }
}

/* ---------- 后缀：调用 / 索引 ---------- */
static Expr *parse_postfix(Parser *p) {
    Expr *e = parse_primary(p);
    for (;;) {
        const Token *t = peek(p);
        if (t->kind == TK_LPAREN) {
            advance(p);
            ChVec args;
            ch_vec_init(&args, sizeof(Expr*));
            skip_newlines(p);
            if (!check(p, TK_RPAREN)) {
                do {
                    skip_newlines(p);
                    Expr *a = parse_expr(p);
                    Expr **slot = ch_vec_push(&args);
                    *slot = a;
                    skip_newlines(p);
                } while (match(p, TK_COMMA));
            }
            skip_newlines(p);
            expect(p, TK_RPAREN, "')'");
            int ac = (int)args.len;
            Expr **arr = ch_arena_alloc(p->arena, ac * sizeof(Expr*));
            memcpy(arr, args.data, ac * sizeof(Expr*));
            ch_vec_free(&args);
            e = ch_ast_call(p->arena, e->line, e->col, e, arr, ac);
        } else if (t->kind == TK_LBRACKET) {
            advance(p);
            Expr *idx = parse_expr(p);
            expect(p, TK_RBRACKET, "']'");
            e = ch_ast_index(p->arena, e->line, e->col, e, idx);
        } else if (t->kind == TK_DOT) {
            advance(p);
            const Token *name = expect(p, TK_IDENT, "成员名");
            e = ch_ast_member(p->arena, e->line, e->col, e, name->text);
        } else {
            break;
        }
    }
    return e;
}

/* ---------- 一元 ---------- */
static Expr *parse_unary(Parser *p) {
    const Token *t = peek(p);
    if (t->kind == TK_MINUS || t->kind == TK_BANG || t->kind == TK_KW_NOT) {
        advance(p);
        Expr *operand = parse_unary(p);
        return ch_ast_unary(p->arena, t->line, t->col, t->kind == TK_KW_NOT ? TK_BANG : t->kind, operand);
    }
    return parse_postfix(p);
}

/* ---------- 幂（右结合） ---------- */
static Expr *parse_power(Parser *p) {
    Expr *base = parse_unary(p);
    if (check(p, TK_CARET)) {
        const Token *t = peek(p);
        advance(p);
        Expr *exp = parse_power(p); /* 右结合 */
        return ch_ast_binary(p->arena, t->line, t->col, TK_CARET, base, exp);
    }
    return base;
}

/* ---------- 乘除 ---------- */
static Expr *parse_multiplicative(Parser *p) {
    Expr *e = parse_power(p);
    while (check(p, TK_STAR) || check(p, TK_SLASH) || check(p, TK_PERCENT)) {
        TokenKind op = peek(p)->kind;
        int line = peek(p)->line, col = peek(p)->col;
        advance(p);
        Expr *rhs = parse_power(p);
        e = ch_ast_binary(p->arena, line, col, op, e, rhs);
    }
    return e;
}

/* ---------- 加减 ---------- */
static Expr *parse_additive(Parser *p) {
    Expr *e = parse_multiplicative(p);
    while (check(p, TK_PLUS) || check(p, TK_MINUS)) {
        TokenKind op = peek(p)->kind;
        int line = peek(p)->line, col = peek(p)->col;
        advance(p);
        Expr *rhs = parse_multiplicative(p);
        e = ch_ast_binary(p->arena, line, col, op, e, rhs);
    }
    return e;
}

/* ---------- 关系 ---------- */
static Expr *parse_relational(Parser *p) {
    Expr *e = parse_additive(p);
    while (check(p, TK_LT) || check(p, TK_LE) || check(p, TK_GT) || check(p, TK_GE)) {
        TokenKind op = peek(p)->kind;
        int line = peek(p)->line, col = peek(p)->col;
        advance(p);
        Expr *rhs = parse_additive(p);
        e = ch_ast_binary(p->arena, line, col, op, e, rhs);
    }
    return e;
}

/* ---------- 相等 ---------- */
static Expr *parse_equality(Parser *p) {
    Expr *e = parse_relational(p);
    while (check(p, TK_EQ) || check(p, TK_NE)) {
        TokenKind op = peek(p)->kind;
        int line = peek(p)->line, col = peek(p)->col;
        advance(p);
        Expr *rhs = parse_relational(p);
        e = ch_ast_binary(p->arena, line, col, op, e, rhs);
    }
    return e;
}

/* ---------- 逻辑与 ---------- */
static Expr *parse_and(Parser *p) {
    Expr *e = parse_equality(p);
    while (check(p, TK_ANDAND) || check(p, TK_KW_AND)) {
        int line = peek(p)->line, col = peek(p)->col;
        advance(p);
        Expr *rhs = parse_equality(p);
        e = ch_ast_binary(p->arena, line, col, TK_ANDAND, e, rhs);
    }
    return e;
}

/* ---------- 逻辑或 ---------- */
static Expr *parse_or(Parser *p) {
    Expr *e = parse_and(p);
    while (check(p, TK_OROR) || check(p, TK_KW_OR)) {
        int line = peek(p)->line, col = peek(p)->col;
        advance(p);
        Expr *rhs = parse_and(p);
        e = ch_ast_binary(p->arena, line, col, TK_OROR, e, rhs);
    }
    return e;
}

/* ---------- 赋值（右结合） ---------- */
static Expr *parse_assignment(Parser *p) {
    Expr *e = parse_or(p);
    if (check(p, TK_ASSIGN)) {
        int line = peek(p)->line, col = peek(p)->col;
        advance(p);
        Expr *val = parse_assignment(p); /* 右结合 */
        e = ch_ast_assign(p->arena, line, col, e, val);
    }
    return e;
}

static Expr *parse_expr(Parser *p) {
    return parse_assignment(p);
}

/* 当前记号能否作为一个新输出项的起点（仅用于连续多项打印）。 */
static bool starts_expr(Parser *p) {
    switch (peek(p)->kind) {
    case TK_INT: case TK_FLOAT: case TK_STRING: case TK_ISTRING:
    case TK_IDENT: case TK_VARREF:
    case TK_KW_TRUE: case TK_KW_FALSE: case TK_KW_NIL:
    case TK_LPAREN: case TK_LBRACKET: case TK_LBRACE:
    case TK_MINUS: case TK_BANG: case TK_KW_NOT:
        return true;
    default:
        return false;
    }
}

/* ---------- 语句块 ---------- */
/* 缩进为主（新式），「结束」兼容保留（旧式）。
 * 新式：头行换行后紧跟缩进 → 消费 TK_INDENT，语句循环到 TK_DEDENT；
 *       DEDENT 后可选消费一个「结束」（兼容「缩进体 + 结束」混用）。
 * 旧式：语句循环直到「结束」/「否则」（容忍装饰性缩进），由调用方期望「结束」。
 * *indent_style 置 true 表示块由缩进结束（调用方无需再期望「结束」）。 */
static Stmt *parse_block(Parser *p, bool *indent_style) {
    ChVec stmts;
    ch_vec_init(&stmts, sizeof(Stmt*));
    if (indent_style) *indent_style = false;
    skip_newlines(p);
    if (check(p, TK_INDENT)) {
        /* 新式：缩进块 */
        advance(p);
        for (;;) {
            skip_newlines(p);
            if (check(p, TK_INDENT)) {
                err(p, peek(p)->line, peek(p)->col,
                    "意外的缩进（块内语句应与块首行对齐，跨行表达式请用括号）");
                advance(p);
                continue;
            }
            if (check(p, TK_DEDENT) || check(p, TK_EOF) ||
                check(p, TK_KW_END) || check(p, TK_KW_ELSE))
                break;
            Stmt *s = parse_stmt(p);
            if (s) {
                Stmt **slot = ch_vec_push(&stmts);
                *slot = s;
            } else {
                sync_stmt(p);
                if (check(p, TK_EOF) || check(p, TK_DEDENT) ||
                    check(p, TK_KW_END) || check(p, TK_KW_ELSE))
                    break;
            }
        }
        if (check(p, TK_DEDENT)) {
            advance(p);
            if (indent_style) *indent_style = true;
            skip_newlines(p);
            match(p, TK_KW_END); /* 兼容：缩进体后跟「结束」 */
        }
    } else {
        /* 旧式：语句循环直到「结束」/「否则」，容忍装饰性缩进 */
        while (!check(p, TK_EOF) && !check(p, TK_KW_END) && !check(p, TK_KW_ELSE)) {
            if (check(p, TK_INDENT) || check(p, TK_DEDENT)) { advance(p); continue; }
            Stmt *s = parse_stmt(p);
            if (s) {
                Stmt **slot = ch_vec_push(&stmts);
                *slot = s;
            }
            skip_newlines(p);
        }
    }
    int sc = (int)stmts.len;
    Stmt **arr = ch_arena_alloc(p->arena, sc * sizeof(Stmt*));
    memcpy(arr, stmts.data, sc * sizeof(Stmt*));
    ch_vec_free(&stmts);
    return ch_stmt_block(p->arena, 0, 0, arr, sc);
}

/* ---------- 窗口语句 ---------- */

/* 取编码词（类型1~类型5 等）尾部的数字，词法表保证 1~5 */
static int win_code_digit(const Token *t) {
    size_t n = strlen(t->text);
    return (n > 0 && t->text[n - 1] >= '1' && t->text[n - 1] <= '5')
         ? t->text[n - 1] - '0' : 0;
}

/* 期望窗口编码词，返回 1~5；不匹配时报错并返回 0 */
static int expect_win_code(Parser *p, TokenKind kind, const char *what) {
    const Token *t = peek(p);
    if (t->kind != kind) {
        err(p, t->line, t->col, "窗口语句期望 %sN（N 为 1~5），实际为 %s",
            what, ch_token_kind_name(t->kind));
        return 0;
    }
    advance(p);
    int d = win_code_digit(t);
    if (d == 0) err(p, t->line, t->col, "%s编码超出范围（N 为 1~5）", what);
    return d;
}

/* 期望窗口小节词（标题 / 窗口内容） */
static bool expect_win_label(Parser *p, const char *label) {
    const Token *t = peek(p);
    if (t->kind == TK_IDENT && strcmp(t->text, label) == 0) {
        advance(p);
        return true;
    }
    err(p, t->line, t->col, "窗口语句期望 '%s'，实际为 %s", label,
        ch_token_kind_name(t->kind));
    return false;
}

/* 解析窗口标题/内容：必须紧跟一个文字字面量（支持插值） */
static Expr *parse_win_text(Parser *p, const char *label) {
    const Token *t = peek(p);
    if (t->kind != TK_STRING && t->kind != TK_ISTRING) {
        err(p, t->line, t->col, "'%s' 后应为双引号文字，实际为 %s",
            label, ch_token_kind_name(t->kind));
        return NULL;
    }
    return parse_primary(p);
}

/* 按钮名 -> 按钮编号（确定=1 取消=2 重试=4 是=6 否=7） */
static int win_button_id(Parser *p, const char *name, int line, int col) {
    if (strcmp(name, "确定") == 0) return 1;
    if (strcmp(name, "取消") == 0) return 2;
    if (strcmp(name, "重试") == 0) return 4;
    if (strcmp(name, "是") == 0) return 6;
    if (strcmp(name, "否") == 0) return 7;
    err(p, line, col, "未知的按钮名 '%s'（可用：确定 / 取消 / 重试 / 是 / 否）", name);
    return 0;
}

/* ---------- 语句 ---------- */
static Stmt *parse_stmt(Parser *p) {
    skip_newlines(p);
    const Token *t = peek(p);
    int line = t->line, col = t->col;

    switch (t->kind) {
    case TK_KW_VAR:
        /* 「变量」定义已废弃，给出改用提示 */
        advance(p);
        err_var_deprecated(p, line, col);
        sync_stmt(p);
        return NULL;
    case TK_KW_NUMVAR:
    case TK_KW_FLOATVAR:
    case TK_KW_STRVAR:
    case TK_KW_ALPHAVAR:
    case TK_KW_BOOLVAR:
    case TK_KW_LISTVAR:
    case TK_KW_DICTVAR:
    case TK_KW_FUNCVAR: {
        int kind = t->kind == TK_KW_NUMVAR   ? VK_NUM
                 : t->kind == TK_KW_FLOATVAR ? VK_FLOAT
                 : t->kind == TK_KW_STRVAR   ? VK_STR
                 : t->kind == TK_KW_ALPHAVAR ? VK_ALPHA
                 : t->kind == TK_KW_BOOLVAR  ? VK_BOOL
                 : t->kind == TK_KW_LISTVAR  ? VK_LIST
                 : t->kind == TK_KW_DICTVAR  ? VK_DICT
                                             : VK_FUNC;
        advance(p);
        const char *vname = NULL;
        ChType *vannot = NULL;
        Expr *vinit = NULL;
        parse_typed_var(p, kind, line, col, &vname, &vannot, &vinit);
        return ch_stmt_var(p->arena, line, col, vname, vannot, vinit);
    }
    case TK_KW_INPUT: {
        /* 输入 【变量名】（也接受直接写变量名）：按定义词类型降糖为赋值 */
        advance(p);
        const Token *vt = peek(p);
        if (vt->kind != TK_IDENT && vt->kind != TK_VARREF) {
            err(p, vt->line, vt->col, "输入语句后应为要接收值的变量名，如：输入 【A】");
            sync_stmt(p);
            return NULL;
        }
        advance(p);
        int kind = var_kind_get(p, vt->text);
        const char *readfn = NULL;
        switch (kind) {
        case VK_NUM:   readfn = "读整数"; break;
        case VK_FLOAT: readfn = "读小数"; break;
        case VK_STR:   readfn = "读文字"; break;
        case VK_ALPHA: readfn = "读字母"; break;
        default:
            if (kind == VK_NONE)
                err(p, vt->line, vt->col,
                    "「%s」未用定义词声明，输入语句只能作用于 数字变量/小数变量/字符变量/字母变量",
                    vt->text);
            else
                err(p, vt->line, vt->col,
                    "布尔/列表/字典变量不支持输入语句");
            sync_stmt(p);
            return NULL;
        }
        Expr *callee = ch_ast_ident(p->arena, line, col, readfn);
        Expr *call = ch_ast_call(p->arena, line, col, callee, NULL, 0);
        Expr *target = ch_ast_ident(p->arena, line, col, vt->text);
        match(p, TK_SEMI);
        return ch_stmt_assign(p->arena, line, col, target, call);
    }
    case TK_KW_CONST: {
        advance(p);
        const Token *name = expect(p, TK_IDENT, "常量名");
        expect(p, TK_ASSIGN, "'='");
        Expr *init = parse_expr(p);
        match(p, TK_SEMI);
        return ch_stmt_const(p->arena, line, col, name->text, init);
    }
    case TK_KW_RETURN: {
        advance(p);
        Expr *val = NULL;
        if (!check(p, TK_NEWLINE) && !check(p, TK_SEMI) && !check(p, TK_KW_END) &&
            !check(p, TK_KW_ELSE) && !check(p, TK_DEDENT) && !check(p, TK_EOF))
            val = parse_expr(p);
        match(p, TK_SEMI);
        return ch_stmt_return(p->arena, line, col, val);
    }
    case TK_KW_IF: {
        advance(p);
        Expr *cond = NULL;
        if (p->win_result && check(p, TK_IDENT) &&
            strcmp(peek(p)->text, "按下") == 0) {
            /* 窗口分支：如果 按下"按钮名" → 窗口结果 == 按钮编号 */
            advance(p);
            const Token *bn = peek(p);
            if (bn->kind == TK_STRING) {
                advance(p);
                int id = win_button_id(p, bn->sval ? bn->sval : "", bn->line, bn->col);
                Expr *lhs = ch_ast_ident(p->arena, line, col, p->win_result);
                cond = ch_ast_binary(p->arena, line, col, TK_EQ, lhs,
                                     ch_ast_int(p->arena, line, col, id));
            } else {
                err(p, bn->line, bn->col,
                    "「按下」后应为按钮名文字（\"确定\"/\"取消\"/\"重试\"/\"是\"/\"否\"）");
                advance(p);
                cond = ch_ast_int(p->arena, line, col, 0);
            }
        } else {
            cond = parse_expr(p);
        }
        skip_newlines(p);
        bool ind1 = false;
        Stmt *then_b = parse_block(p, &ind1);
        Stmt *else_b = NULL;
        skip_newlines(p);          /* 允许「结束」与「否则」分行书写 */
        if (ind1) {
            /* 新式：缩进块已自行收尾，直接看「否则」 */
            if (match(p, TK_KW_ELSE)) {
                skip_newlines(p);
                bool ind2 = false;
                else_b = parse_block(p, &ind2);
                if (!ind2) expect(p, TK_KW_END, "'结束'");
            }
        } else {
            /* 旧式：需要「结束」收尾 */
            expect(p, TK_KW_END, "'结束'");
            skip_newlines(p);
            if (match(p, TK_KW_ELSE)) {
                skip_newlines(p);
                /* 否则 块 */
                bool ind2 = false;
                else_b = parse_block(p, &ind2);
                if (!ind2) expect(p, TK_KW_END, "'结束'");
            }
        }
        return ch_stmt_if(p->arena, line, col, cond, then_b, else_b);
    }
    case TK_KW_WHILE: {
        advance(p);
        Expr *cond = parse_expr(p);
        skip_newlines(p);
        bool ind = false;
        Stmt *body = parse_block(p, &ind);
        if (!ind) expect(p, TK_KW_END, "'结束'");
        return ch_stmt_while(p->arena, line, col, cond, body);
    }
    case TK_KW_FOR: {
        advance(p);
        const Token *var = expect(p, TK_IDENT, "循环变量");
        expect(p, TK_ASSIGN, "'='");
        Expr *start = parse_expr(p);
        /* 到 */
        if (check(p, TK_IDENT) && strcmp(peek(p)->text, "到") == 0) advance(p);
        else err(p, peek(p)->line, peek(p)->col, "期望 '到'");
        Expr *end = parse_expr(p);
        skip_newlines(p);
        bool ind = false;
        Stmt *body = parse_block(p, &ind);
        if (!ind) expect(p, TK_KW_END, "'结束'");
        return ch_stmt_for(p->arena, line, col, var->text, start, end, body);
    }
    case TK_KW_BREAK:    advance(p); match(p, TK_SEMI); return ch_stmt_break(p->arena, line, col);
    case TK_KW_CONTINUE: advance(p); match(p, TK_SEMI); return ch_stmt_continue(p->arena, line, col);
    case TK_KW_PRINT: {
        advance(p);
        Expr *e = parse_expr(p);
        /* 连续书写多个输出项时，各项自动转文字并以一个空格分隔：
         * 打印 "变量a:" 【a】"123" → "变量a: " + 转文字(a) + " 123" */
        if (starts_expr(p)) {
            Expr *acc = to_text_expr(p, e, line, col);
            while (starts_expr(p)) {
                Expr *sep = ch_ast_string(p->arena, line, col, " ");
                acc = ch_ast_binary(p->arena, line, col, TK_PLUS, acc, sep);
                Expr *item = parse_expr(p);
                Expr *text = to_text_expr(p, item, line, col);
                acc = ch_ast_binary(p->arena, line, col, TK_PLUS, acc, text);
            }
            e = acc;
        }
        match(p, TK_SEMI);
        return ch_stmt_print(p->arena, line, col, e);
    }
    case TK_KW_WINDOW: {
        advance(p);
        int wtype  = expect_win_code(p, TK_KW_WIN_TYPE,  "类型");
        int wstyle = expect_win_code(p, TK_KW_WIN_STYLE, "样式");
        int wbtns  = expect_win_code(p, TK_KW_WIN_BTNS, "选项类型");
        (void)expect_win_label(p, "标题");
        Expr *wtitle = parse_win_text(p, "标题");
        (void)expect_win_label(p, "窗口内容");
        Expr *wbody = parse_win_text(p, "窗口内容");

        /* 降糖：调用内置函数 弹出窗口(类型, 样式, 选项类型, 标题, 内容) */
        Expr **wargs = ch_arena_alloc(p->arena, 5 * sizeof(Expr *));
        wargs[0] = ch_ast_int(p->arena, line, col, wtype);
        wargs[1] = ch_ast_int(p->arena, line, col, wstyle);
        wargs[2] = ch_ast_int(p->arena, line, col, wbtns);
        wargs[3] = wtitle;
        wargs[4] = wbody;
        Expr *wcallee = ch_ast_ident(p->arena, line, col, "弹出窗口");
        Expr *wcall = ch_ast_call(p->arena, line, col, wcallee, wargs, 5);
        match(p, TK_SEMI);
        skip_newlines(p);
        if (!check(p, TK_INDENT)) {
            /* 无分支：直接弹窗，忽略按钮结果 */
            return ch_stmt_expr(p->arena, line, col, wcall);
        }
        /* 带分支的缩进块：临时变量接住按钮结果，
         * 块内可用「如果 按下"按钮名"」编写按下分支（名字含 @，用户标识符不可能冲突） */
        char namebuf[32];
        snprintf(namebuf, sizeof(namebuf), "窗口结果@%d", ++p->win_counter);
        const char *tmpname = ch_arena_strdup(p->arena, namebuf);
        Stmt *varstmt = ch_stmt_var(p->arena, line, col, tmpname, NULL, wcall);
        const char *saved = p->win_result;
        p->win_result = tmpname;
        bool wind = false;
        Stmt *wblock = parse_block(p, &wind);
        p->win_result = saved;
        int wn = wblock->u.block.count;
        Stmt **warr = ch_arena_alloc(p->arena, (size_t)(wn + 1) * sizeof(Stmt *));
        warr[0] = varstmt;
        if (wn) memcpy(warr + 1, wblock->u.block.stmts, (size_t)wn * sizeof(Stmt *));
        return ch_stmt_block(p->arena, line, col, warr, wn + 1);
    }
    case TK_KW_END:
        /* 不应在语句解析中遇到，交给上层 */
        return NULL;
    default: {
        /* 表达式语句或赋值 */
        Expr *e = parse_expr(p);
        match(p, TK_SEMI);
        /* 如果顶层是赋值，用 ST_ASSIGN；否则 ST_EXPR */
        if (e && e->kind == EX_ASSIGN)
            return ch_stmt_assign(p->arena, line, col, e->u.assign.target, e->u.assign.value);
        return ch_stmt_expr(p->arena, line, col, e);
    }
    }
}

/* ---------- 顶层声明 ---------- */
static Decl *parse_decl(Parser *p) {
    skip_newlines(p);
    const Token *t = peek(p);
    int line = t->line, col = t->col;

    if (t->kind == TK_KW_FN) {
        advance(p);
        const Token *name = expect(p, TK_IDENT, "函数名");
        expect(p, TK_LPAREN, "'('");
        ChVec params;
        ch_vec_init(&params, sizeof(Param));
        bool is_variadic = false;
        const char *variadic_name = NULL;
        skip_newlines(p);
        if (!check(p, TK_RPAREN)) {
            do {
                skip_newlines(p);
                if (check(p, TK_ELLIPSIS)) {
                    is_variadic = true;
                    advance(p);
                    /* 可选收集列表名：...其余 */
                    if (check(p, TK_IDENT)) {
                        variadic_name = peek(p)->text;
                        advance(p);
                    }
                    break;
                }
                const Token *pn = expect(p, TK_IDENT, "参数名");
                ChType *pa = NULL;
                if (match(p, TK_COLON)) pa = parse_type(p);
                Expr *def = NULL;
                if (match(p, TK_ASSIGN)) def = parse_expr(p);
                Param *slot = ch_vec_push(&params);
                slot->name = pn->text;
                slot->type_annot = pa;
                slot->default_val = def;
                skip_newlines(p);
            } while (match(p, TK_COMMA));
        }
        skip_newlines(p);
        expect(p, TK_RPAREN, "')'");
        ChType *ret = NULL;
        if (match(p, TK_ARROW)) ret = parse_type(p);
        skip_newlines(p);
        bool ind = false;
        size_t saved_vartypes = p->vartypes.len;   /* 函数体不感知外层变量词类别 */
        Stmt *body = parse_block(p, &ind);
        if (!ind) expect(p, TK_KW_END, "'结束'");
        p->vartypes.len = saved_vartypes;
        int pc = (int)params.len;
        Param *parr = ch_arena_alloc(p->arena, (size_t)(pc ? pc : 1) * sizeof(Param));
        if (pc) memcpy(parr, params.data, (size_t)pc * sizeof(Param));
        ch_vec_free(&params);
        return ch_decl_func(p->arena, line, col, name->text, parr, pc,
                            is_variadic, variadic_name, ret, body);
    }
    if (t->kind == TK_KW_VAR) {
        /* 「变量」定义已废弃（顶层），给出改用提示 */
        advance(p);
        err_var_deprecated(p, line, col);
        sync_stmt(p);
        return NULL;
    }
    if (t->kind == TK_KW_NUMVAR || t->kind == TK_KW_FLOATVAR ||
        t->kind == TK_KW_STRVAR || t->kind == TK_KW_ALPHAVAR ||
        t->kind == TK_KW_BOOLVAR || t->kind == TK_KW_LISTVAR ||
        t->kind == TK_KW_DICTVAR || t->kind == TK_KW_FUNCVAR) {
        int kind = t->kind == TK_KW_NUMVAR   ? VK_NUM
                 : t->kind == TK_KW_FLOATVAR ? VK_FLOAT
                 : t->kind == TK_KW_STRVAR   ? VK_STR
                 : t->kind == TK_KW_ALPHAVAR ? VK_ALPHA
                 : t->kind == TK_KW_BOOLVAR  ? VK_BOOL
                 : t->kind == TK_KW_LISTVAR  ? VK_LIST
                 : t->kind == TK_KW_DICTVAR  ? VK_DICT
                                             : VK_FUNC;
        advance(p);
        const char *vname = NULL;
        ChType *vannot = NULL;
        Expr *vinit = NULL;
        parse_typed_var(p, kind, line, col, &vname, &vannot, &vinit);
        return ch_decl_var(p->arena, line, col, vname, vannot, vinit);
    }
    if (t->kind == TK_KW_CONST) {
        advance(p);
        const Token *name = expect(p, TK_IDENT, "常量名");
        expect(p, TK_ASSIGN, "'='");
        Expr *init = parse_expr(p);
        match(p, TK_SEMI);
        return ch_decl_const(p->arena, line, col, name->text, init);
    }
    /* 导入 "相对路径.汉"：由加载器展开 */
    if (t->kind == TK_KW_IMPORT) {
        advance(p);
        const Token *path = expect(p, TK_STRING, "模块路径文字");
        match(p, TK_SEMI);
        return ch_decl_import(p->arena, line, col, path->sval ? path->sval : "");
    }
    if (t->kind == TK_KW_FROM) {
        err(p, line, col, "「从」形式的选择性导入尚未实现，已跳过");
        sync_stmt(p);
        return NULL;
    }
    /* 顶层语句：赋值 / 打印 / 表达式 / 控制流等 */
    {
        Stmt *s = parse_stmt(p);
        if (s) return ch_decl_stmt(p->arena, line, col, s);
    }
    err(p, line, col, "顶层期望声明，实际为 %s", ch_token_kind_name(t->kind));
    sync_stmt(p);
    return NULL;
}

AstNode **ch_parse(ChArena *arena, ChDiagList *diags,
                   const Token *tokens, size_t ntokens, int *out_count) {
    Parser p = { arena, diags, tokens, 0, ntokens, NULL, 0, {0} };
    ch_vec_init(&p.vartypes, sizeof(PVarKind));
    ChVec decls;
    ch_vec_init(&decls, sizeof(AstNode*));
    skip_newlines(&p);
    while (!check(&p, TK_EOF)) {
        /* 顶层容错：跳过残留的取消缩进；缩进的顶层语句报错 */
        if (check(&p, TK_DEDENT)) { advance(&p); skip_newlines(&p); continue; }
        if (check(&p, TK_INDENT)) {
            err(&p, peek(&p)->line, peek(&p)->col, "顶层语句不应缩进");
            advance(&p);
            skip_newlines(&p);
            continue;
        }
        size_t before = p.pos;
        Decl *d = parse_decl(&p);
        if (d) {
            AstNode **slot = ch_vec_push(&decls);
            *slot = ch_node_decl(arena, d);
        }
        /* 保证错误恢复一定前进，避免顶层出现孤立「结束」时死循环 */
        if (!d && p.pos == before) advance(&p);
        skip_newlines(&p);
    }
    int count = (int)decls.len;
    AstNode **arr = ch_arena_alloc(arena, count * sizeof(AstNode*));
    memcpy(arr, decls.data, count * sizeof(AstNode*));
    ch_vec_free(&decls);
    *out_count = count;
    return arr;
}
