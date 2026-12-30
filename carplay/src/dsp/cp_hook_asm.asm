; int cp_on_stack(int (*fn)(void *), void *arg, void *top): calls fn(arg) with the stack at top. Own code.
        .global _cp_on_stack
        .text
_cp_on_stack:
        MV      .L2X  A6,B5
        STW     .D2T2 B15,*-B5[2]
        STW     .D2T2 B3,*-B5[1]
        SUB     .L2   B5,16,B15
        B       .S2X  A4
        MV      .L1X  B4,A4
        ADDKPC  .S2   back,B3,3
back:   LDW     .D2T2 *+B15[3],B3
        LDW     .D2T2 *+B15[2],B15
        NOP     4
        B       .S2   B3
        NOP     5
