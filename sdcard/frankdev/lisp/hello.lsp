; uLisp on frank-dev: hello
(defun fact (n) (if (< n 2) 1 (* n (fact (1- n)))))
(format t "Hello from uLisp on frank-dev!~%")
(format t "(fact 12) = ~a~%" (fact 12))
(format t "squares: ~a~%" (mapcar (lambda (x) (* x x)) '(1 2 3 4 5 6 7 8 9 10)))
(defvar *fruits* '("apple" "pear" "plum"))
(dolist (f *fruits*) (format t "  ~a has ~a letters~%" f (length f)))
(format t "pi is about ~a~%" (* 4 (atan 1)))
(format t "millis: ~a~%" (millis))
