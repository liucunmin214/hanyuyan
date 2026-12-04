import { EditorView } from '@codemirror/view';
import { HighlightStyle, syntaxHighlighting } from '@codemirror/language';
import { tags as t } from '@lezer/highlight';

export function buildEditorTheme({ palette, accent, fontSize, isDark }) {
  const c = palette.hl;

  const base = EditorView.theme(
    {
      '&': {
        color: c.text,
        backgroundColor: 'transparent',
        fontSize: fontSize + 'px',
        height: '100%',
      },
      '.cm-scroller': {
        fontFamily: '"Cascadia Code", Consolas, "Microsoft YaHei UI", monospace',
        lineHeight: '1.72',
        padding: '6px 0 24px',
      },
      '.cm-content': { caretColor: accent, padding: '8px 0' },
      '.cm-cursor, .cm-dropCursor': { borderLeftColor: accent, borderLeftWidth: '2px' },
      '&.cm-focused .cm-selectionBackground, .cm-selectionBackground, .cm-content ::selection': {
        backgroundColor: c.selection,
      },
      '.cm-activeLine': { backgroundColor: c.activeLine },
      '.cm-gutters': {
        backgroundColor: 'transparent',
        color: c.gutter,
        border: 'none',
        paddingRight: '6px',
      },
      '.cm-activeLineGutter': { backgroundColor: 'transparent', color: c.text },
      '.cm-lineNumbers .cm-gutterElement': { padding: '0 10px 0 16px', minWidth: '40px' },
      '.cm-selectionMatch': { backgroundColor: 'rgba(125, 211, 252, 0.18)' },
      '.cm-matchingBracket, &.cm-focused .cm-matchingBracket': {
        backgroundColor: 'rgba(125, 211, 252, 0.18)',
        outline: '1px solid rgba(125, 211, 252, 0.35)',
      },
      '.cm-panels': { backgroundColor: 'transparent', color: c.text },
      '.cm-tooltip': {
        backgroundColor: palette.ui ? palette.ui['--panel'] : '#1a202b',
        border: '1px solid #2f3846',
        borderRadius: '8px',
      },
    },
    { dark: isDark }
  );

  const highlight = HighlightStyle.define([
    { tag: t.keyword, color: c.kw, fontWeight: '600' },
    { tag: t.typeName, color: c.type },
    { tag: t.string, color: c.str },
    { tag: t.number, color: c.num },
    { tag: [t.bool, t.null], color: c.num },
    { tag: t.comment, color: c.com, fontStyle: 'italic' },
    { tag: [t.function(t.variableName), t.function(t.propertyName)], color: c.fn },
    { tag: t.variableName, color: c.text },
    { tag: t.propertyName, color: c.text },
    { tag: t.operator, color: c.op },
    { tag: t.punctuation, color: c.op },
    { tag: t.bracket, color: c.op },
  ]);

  return [base, syntaxHighlighting(highlight)];
}