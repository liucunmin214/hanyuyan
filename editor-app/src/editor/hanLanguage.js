import { StreamLanguage } from '@codemirror/language';

/* 汉语言关键字（与 src/lexer/keywords.c 保持一致，含窗口编码词） */
const KEYWORDS = new Set([
  '函数', '定义', '返回', '变量', '令', '常量',
  '数字变量', '小数变量', '字符变量', '字母变量', '布尔变量',
  '列表变量', '字典变量', '函数变量', '输入',
  '如果', '若', '否则', '不然',
  '当', '循环', '只要', '对于', '遍历',
  '结束', '完了', '打印', '输出', '显示',
  '真', '是', '假', '否', '空', '无',
  '与', '且', '或', '非',
  '跳出', '停止', '继续', '跳过',
  '导入', '引用', '从',
  '窗口', '标题', '窗口内容', '按下',
  '类型1', '类型2', '类型3', '类型4', '类型5',
  '样式1', '样式2', '样式3', '样式4', '样式5',
  '选项类型1', '选项类型2', '选项类型3', '选项类型4', '选项类型5',
]);

const TYPES = new Set(['整数', '小数', '文字', '布尔', '列表', '字典', '函数']);

const IDENT_RE = /^[\u3400-\u4dbf\u4e00-\u9fa5A-Za-z_][\u3400-\u4dbf\u4e00-\u9fa5A-Za-z0-9_]*/;
const NUMBER_RE = /^(?:0[xX][0-9a-fA-F_]+|0[bB][01_]+|\d[\d_]*(?:\.\d[\d_]*)?(?:[eE][+-]?\d+)?)/;

export const hanLanguage = StreamLanguage.define({
  name: 'hanyuyan',
  startState: () => ({ block: false }),
  token(stream, state) {
    if (state.block) {
      if (stream.match('*/')) { state.block = false; return 'comment'; }
      stream.next();
      return 'comment';
    }
    if (stream.match('/*')) { state.block = true; return 'comment'; }
    if (stream.match('#')) { stream.skipToEnd(); return 'comment'; }
    if (stream.match(/^"(?:[^"\\]|\\.)*"?/)) return 'string';
    if (stream.match(NUMBER_RE)) return 'number';
    if (stream.match(/^【|^】/)) return 'bracket';
    if (stream.match(IDENT_RE)) {
      const word = stream.current();
      if (KEYWORDS.has(word)) return 'keyword';
      if (TYPES.has(word)) return 'typeName';
      if (stream.peek() === '(') return 'variableName.function';
      return 'variableName';
    }
    if (stream.match(/^(?:=>|->|==|!=|<=|>=|&&|\|\|)/)) return 'operator';
    if (stream.match(/^[+\-*/%^=<>!&|~]+/)) return 'operator';
    stream.next();
    return null;
  },
  languageData: {
    commentTokens: { line: '#', block: { open: '/*', close: '*/' } },
  },
});