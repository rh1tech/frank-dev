program Hello;
{ Turbo Pascal on frank-dev: translated by p2c, compiled by TinyCC, run }
uses Crt;
type
  TList = array[1..10] of integer;
var
  i: integer;
  sq: TList;
  name: string;

function Fact(n: integer): longint;
begin
  if n < 2 then Fact := 1 else Fact := n * Fact(n - 1)
end;

begin
  TextColor(Yellow);
  Writeln('Hello from Turbo Pascal on frank-dev!');
  TextColor(LightGray);
  for i := 1 to 10 do sq[i] := i * i;
  Write('squares:');
  for i := 1 to 10 do Write(' ', sq[i]);
  Writeln;
  Writeln('12! = ', Fact(12));
  name := 'frank';
  Writeln('Hi, ', name, ': ', Length(name), ' letters, upcase ', UpCase(name[1]));
  Writeln('pi = ', Pi:0:6, ', sqrt(2) = ', Sqrt(2):0:6);
  GotoXY(40, WhereY); TextColor(LightCyan); Writeln('(GotoXY to column 40)');
  TextColor(LightGray);
end.
