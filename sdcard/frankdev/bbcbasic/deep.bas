REM Recursion until it is too deep: an error, not a crash
PRINT FNdepth(1)
END
DEF FNdepth(N%)
IF N% MOD 500 = 0 THEN PRINT N%
= FNdepth(N% + 1)
