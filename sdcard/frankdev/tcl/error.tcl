# An error in f (line 3), called from line 5: the IDE shows it and goes there
proc f {x} {
    expr {10 / $x}
}
foreach v {5 2 0} { puts [f $v] }
