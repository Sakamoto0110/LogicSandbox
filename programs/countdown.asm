.op STEP 1 SUB 1 OUT
.vector 0 service
LDI 3
loop: STEP
JNZ loop
HALT

.org 32
service: LDI 99
OUT
IRET
