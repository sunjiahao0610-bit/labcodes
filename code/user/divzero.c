#include <stdio.h>
#include <ulib.h>

int zero;

int
main(void) {
    /* 分子声明为 volatile，避免编译器把 1/zero 常量折叠掉，
       强制真正执行 RISC-V 的 div 指令（除零返回 -1）。 */
    volatile int one = 1;
    cprintf("value is %d.\n", one / zero);
    panic("FAIL: T.T\n");
}

