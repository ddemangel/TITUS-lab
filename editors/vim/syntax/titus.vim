if exists('b:current_syntax') | finish | endif
syntax keyword titusKeyword function type return print if else for each in try catch use allow sql once
syntax keyword titusBoolean true false
syntax keyword titusType number text bool decimal list
syntax keyword titusBuiltin len range append object put keys has_key remove min max count_equal sum sum_squares dot column database ensure signing_keys sign verify encryption_keys encrypt decrypt json_parse json_text
syntax match titusNumber /\<\d\+\(\.\d\+\)\?\>/
syntax region titusString start=/"/ skip=/""/ end=/"/ oneline
syntax match titusComment /#.*/
highlight default link titusKeyword Keyword
highlight default link titusBoolean Boolean
highlight default link titusType Type
highlight default link titusBuiltin Function
highlight default link titusNumber Number
highlight default link titusString String
highlight default link titusComment Comment
let b:current_syntax = 'titus'
