.op TICK 1 ADD 1 OUT
.vector 0 service
.vector 1 service
.vector 2 service
.vector 3 service

LDI 200
ADDI 42
ST 0
LD 0
TICK
HALT

.org 32
service:
LDI 99
ST 1
OUT
IRET
