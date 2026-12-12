// An error in f, on line 3: the IDE shows it and goes there
function f(o) {
  return o.missing.field;
}
f({});
