REM The languages' benchmark: a sieve of 8190, ten times
T% = TIME
DIM F%(8190)
FOR R% = 1 TO 10
  F%() = 0
  C% = 0
  FOR I% = 2 TO 8190
    IF F%(I%) = 0 THEN
      C% += 1
      K% = I% + I%
      WHILE K% <= 8190
        F%(K%) = 1
        K% += I%
      ENDWHILE
    ENDIF
  NEXT
NEXT
PRINT "primes: "; C%; ", "; (TIME - T%) * 10; " ms"
