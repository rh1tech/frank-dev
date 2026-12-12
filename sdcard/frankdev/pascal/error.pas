program Error;
{ A mistake on line 5 (no such variable): p2c says so, the IDE goes there }
begin
  Writeln('before');
  Writeln(nosuchthing);
end.
