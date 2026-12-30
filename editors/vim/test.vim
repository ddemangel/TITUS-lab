set nocompatible
set runtimepath^=editors/vim
filetype plugin on
syntax on
edit examples/invoice.titus
call assert_equal('titus', &filetype)
call assert_equal(2, &shiftwidth)
call assert_equal('titusKeyword', synIDattr(synID(1,1,1),'name'))
if len(v:errors)
  for error in v:errors | echom error | endfor
  cquit
endif
qa!
