REM SOUND and ENVELOPE as on the BBC Micro: a scale, a chord, envelopes, noise
PRINT "A scale (channel 1)"
FOR P% = 53 TO 101 STEP 4
  SOUND 1, -12, P%, 3
NEXT
PROCwait
PRINT "A chord: three channels start together (S = 2)"
SOUND &201, -10, 53, 20
SOUND &202, -10, 69, 20
SOUND &203, -10, 81, 20
PROCwait
PRINT "A bell (an amplitude envelope)"
ENVELOPE 1, 1, 0, 0, 0, 0, 0, 0, 126, -2, 0, -1, 126, 0
FOR N% = 1 TO 3
  READ P%
  SOUND 1, 1, P%, 10
NEXT
DATA 89, 101, 117
PROCwait
PRINT "A siren (a pitch envelope)"
ENVELOPE 2, 2, 2, -2, 0, 24, 24, 0, 126, 0, 0, -126, 100, 100
SOUND 2, 2, 81, 60
T% = TIME : REPEAT UNTIL TIME > T% + 150
PROCwait
PRINT "Noise: white, then periodic"
SOUND 0, -15, 4, 5
SOUND 0, 0, 0, 2
SOUND 0, -12, 6, 10
SOUND 0, 0, 0, 2
SOUND 0, -12, 1, 10
PROCwait
PRINT "A tune"
REPEAT
  READ P%, D%
  IF P% >= 0 SOUND 1, -12, P%, D% : SOUND 1, 0, 0, 1
UNTIL P% < 0
PROCwait
PRINT "Done"
END
DEF PROCwait
REM until every channel's queue is empty (ADVAL(-5..-8): the room in each),
REM then the last notes' time
REPEAT UNTIL ADVAL(-5) = 4 AND ADVAL(-6) = 4 AND ADVAL(-7) = 4 AND ADVAL(-8) = 4
T% = TIME : REPEAT UNTIL TIME > T% + 150
ENDPROC
DATA 53, 4, 53, 4, 61, 4, 53, 4, 73, 4, 69, 8
DATA 53, 4, 53, 4, 61, 4, 53, 4, 81, 4, 73, 8, -1, 0
