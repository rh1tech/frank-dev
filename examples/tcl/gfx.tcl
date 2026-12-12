# Graphics through the fk commands: 320x240, 256 colours
fk::gfx::open 320 240 8
for {set i 0} {$i < 64} {incr i} { fk::gfx::palette $i [expr {(($i * 4) << 16) | (255 - $i * 4)}] }
for {set r 120} {$r > 0} {incr r -4} { fk::gfx::disc 160 120 $r [expr {$r / 2 % 64}] }
for {set a 0} {$a < 360} {incr a 10} {
    set t [expr {$a * 3.14159265 / 180}]
    fk::gfx::line 160 120 [expr {160 + int(110 * cos($t))}] [expr {120 + int(110 * sin($t))}] 255
}
fk::gfx::text 8 8 "Jim Tcl + fk::gfx" 255 -1
fk::key_wait
fk::gfx::close
