program Bench;
{ The languages' benchmark: a sieve of 8190, ten times }
uses Dos;
var
  flags: array[0..8190] of boolean;
  i, k, r, count: integer;
  h, m, s, c0, c1: word;
  t0, t1: longint;
begin
  GetTime(h, m, s, c0); t0 := ((longint(m) * 60 + s) * 100 + c0) * 10;
  for r := 1 to 10 do begin
    count := 0;
    for i := 0 to 8190 do flags[i] := true;
    for i := 2 to 8190 do
      if flags[i] then begin
        count := count + 1;
        k := i + i;
        while k <= 8190 do begin flags[k] := false; k := k + i end;
      end;
  end;
  GetTime(h, m, s, c1); t1 := ((longint(m) * 60 + s) * 100 + c1) * 10;
  Writeln('primes: ', count, ', ', t1 - t0, ' ms');
end.
