program GraphDemo;
{ The Graph unit (BGI) on frank-dev: 640x480, 16 colours }
uses Crt, Graph;
var
  Driver, Mode, i: integer;
begin
  Driver := Detect;
  InitGraph(Driver, Mode, '');
  if GraphResult <> grOk then begin Writeln('no graphics'); Halt(1) end;
  SetColor(White);
  Rectangle(0, 0, GetMaxX, GetMaxY);
  for i := 1 to 15 do begin
    SetFillStyle(i mod 12, i);
    Bar(20 + (i - 1) * 40, 60, 50 + (i - 1) * 40, 160);
  end;
  for i := 0 to 15 do begin
    SetColor(i);
    Circle(320, 320, 10 + i * 8);
  end;
  SetFillStyle(SolidFill, Yellow);
  PieSlice(120, 330, 30, 330, 80);
  SetColor(LightGreen);
  SetTextStyle(DefaultFont, HorizDir, 2);
  OutTextXY(20, 20, 'Turbo Pascal Graph on frank-dev');
  SetTextStyle(DefaultFont, VertDir, 1);
  OutTextXY(610, 400, 'BGI');
  repeat until KeyPressed;
  CloseGraph;
end.
