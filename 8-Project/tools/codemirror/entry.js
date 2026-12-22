// Preview/live*.js 用到的 CodeMirror 6 API；新增用途時在這裡 export，再執行 pnpm install && pnpm build
export { EditorState, EditorSelection, StateField, StateEffect, Annotation, Prec } from '@codemirror/state';
export { EditorView, ViewPlugin, Decoration, WidgetType, keymap, placeholder } from '@codemirror/view';
export { defaultKeymap, history, historyKeymap, indentMore, indentLess, insertTab, undo, redo } from '@codemirror/commands';
export { syntaxTree, ensureSyntaxTree, indentUnit } from '@codemirror/language';
export { markdown, commonmarkLanguage, insertNewlineContinueMarkupCommand, deleteMarkupBackward } from '@codemirror/lang-markdown';
export { search, searchKeymap } from '@codemirror/search';
export { GFM } from '@lezer/markdown';
export { IterMode } from '@lezer/common';
