\ The languages' benchmark: a sieve of 8190, ten times
8191 constant size
create flags size allot
variable count
: sieve ( -- )
  flags size 1 fill  0 count !
  size 2 do
    flags i + c@ if
      1 count +!
      i i + begin dup size < while 0 over flags + c!  i + repeat drop
    then
  loop ;
: bench  s" fk_time_us" fk-sym call0  10 0 do sieve loop  s" fk_time_us" fk-sym call0 swap -
  ." primes: " count @ . ." , " 1000 / . ." ms" cr ;
bench
