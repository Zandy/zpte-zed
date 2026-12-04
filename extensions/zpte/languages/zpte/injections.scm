; ZPTE HTML 注入：静态文本段（html_text）按 HTML 语言着色
;
; html_text 为分行化兜底段（grammar 设计：不跨换行）——跨行 HTML 元素
; 按行着色是已知折衷；模板结构（directive/output/comment/fence）不参与
; 注入，由 highlights.scm 负责。
(html_text) @injection.content
(#set! injection.language "html")
