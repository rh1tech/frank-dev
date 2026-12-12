; An error in f (line 3), called from line 4: the IDE shows it and goes there
(define (f x)
  (/ 10 x))
(for-each (lambda (v) (display (f v)) (newline)) '(5 2 0))
