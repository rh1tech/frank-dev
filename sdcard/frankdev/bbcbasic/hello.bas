REM BBC BASIC on frank-dev: hello
PRINT "Hello from BBC BASIC on frank-dev!"
PRINT "2^0.5 = "; SQR(2)
FOR I% = 1 TO 5
  PRINT TAB(I% * 2); STRING$(I%, "*")
NEXT
COLOUR 11 : PRINT "Yellow" : COLOUR 7
PRINT "Привет, мир (UTF-8)"
PRINT "TIME$ = "; TIME$
PROCgreet("frank")
END
DEF PROCgreet(who$)
PRINT "Hi, "; who$; " — from a procedure"
ENDPROC
