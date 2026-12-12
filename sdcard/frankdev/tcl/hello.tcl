# Tcl (Jim) on frank-dev: hello
puts "Hello from Jim Tcl [info version] on frank-dev!"
set squares {}
foreach i {1 2 3 4 5 6 7 8 9 10} { lappend squares [expr {$i * $i}] }
puts "squares: $squares"
array set count {}
foreach c [split mississippi ""] { incr count($c) }
foreach c [lsort [array names count]] { puts -nonewline "$c=$count($c) " }
puts ""
proc fact {n} { expr {$n < 2 ? 1 : $n * [fact [expr {$n - 1}]]} }
puts "20! = [fact 20]"
set text "The quick brown fox jumps over the lazy dog"
puts "long words: [lmap w $text { if {[string length $w] > 4} { set w } else continue }]"
puts [join [lmap w $text { string totitle $w }]]
puts [format "2**0.5 = %.6f" [expr {sqrt(2)}]]
puts "Привет, мир (UTF-8)"
puts "time: [clock format [clock seconds] -format {%Y-%m-%d %H:%M:%S}]"
