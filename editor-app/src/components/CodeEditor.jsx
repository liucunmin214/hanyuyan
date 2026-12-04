import { useEffect, useRef } from 'react';
import { EditorView, keymap, lineNumbers, highlightActiveLine, highlightActiveLineGutter, drawSelection, dropCursor, rectangularSelection, crosshairCursor, highlightSpecialChars } from '@codemirror/view';
import { EditorState, Compartment } from '@codemirror/state';
import { defaultKeymap, history, historyKeymap } from '@codemirror/commands';
import { searchKeymap, highlightSelectionMatches } from '@codemirror/search';
import { bracketMatching, indentOnInput } from '@codemirror/language';
import { hanLanguage } from '../editor/hanLanguage';
import { buildEditorTheme } from '../editor/cmTheme';

export default function CodeEditor({ value, onChange, onCursor, theme }) {
  const hostRef = useRef(null);
  const viewRef = useRef(null);
  const themeComp = useRef(new Compartment());
  const applying = useRef(false);
  const cbRef = useRef({ onChange, onCursor });
  cbRef.current = { onChange, onCursor };

  useEffect(() => {
    const view = new EditorView({
      parent: hostRef.current,
      state: EditorState.create({
        doc: value,
        extensions: [
          lineNumbers(),
          highlightActiveLineGutter(),
          highlightActiveLine(),
          highlightSpecialChars(),
          drawSelection(),
          dropCursor(),
          rectangularSelection(),
          crosshairCursor(),
          history(),
          indentOnInput(),
          bracketMatching(),
          highlightSelectionMatches(),
          keymap.of([...defaultKeymap, ...historyKeymap, ...searchKeymap]),
          hanLanguage,
          EditorView.lineWrapping,
          themeComp.current.of(buildEditorTheme(theme)),
          EditorView.updateListener.of((u) => {
            if (u.docChanged && !applying.current) {
              cbRef.current.onChange(u.state.doc.toString());
            }
            if (u.selectionSet || u.docChanged) {
              const pos = u.state.selection.main.head;
              const line = u.state.doc.lineAt(pos);
              cbRef.current.onCursor({ line: line.number, col: pos - line.from + 1 });
            }
          }),
        ],
      }),
    });
    viewRef.current = view;
    view.focus();
    return () => view.destroy();
    // 仅初始化一次；value 变化由下面的 effect 同步
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, []);

  useEffect(() => {
    const view = viewRef.current;
    if (!view) return;
    if (value === view.state.doc.toString()) return;
    applying.current = true;
    view.dispatch({ changes: { from: 0, to: view.state.doc.length, insert: value } });
    applying.current = false;
  }, [value]);

  useEffect(() => {
    const view = viewRef.current;
    if (!view) return;
    view.dispatch({ effects: themeComp.current.reconfigure(buildEditorTheme(theme)) });
  }, [theme]);

  return <div ref={hostRef} className="flex-1 min-h-0 overflow-hidden" />;
}