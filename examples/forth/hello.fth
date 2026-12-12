\ pForth on frank-dev: hello
." Hello from pForth on frank-dev!" cr
: squares ( n -- )  1+ 1 do i i * . loop ;
." squares: " 10 squares cr
: fact ( n -- n! )  dup 2 < if drop 1 else dup 1- recurse * then ;
." 12! = " 12 fact . cr
\ the board's API by name: fk_beep(hz, ms) and fk_text_cols()
fk: fk_beep beep
660 80 beep call2 drop
." text screen: " s" fk_text_cols" fk-sym call0 . ." columns" cr
