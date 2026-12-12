#include "sys_status.h"

uint8_t sysFlags = 0;

// The stack grows down from the end of SRAM, the heap grows up after the
// global variables. The gap between them is the free RAM.
// No malloc in this project, so __brkval stays 0 and the heap is empty.
extern int __heap_start;
extern int *__brkval;

int freeRam() {
  int stackTop;   // a local variable lives at the current top of the stack
  int heapEnd = (__brkval == 0) ? (int)&__heap_start : (int)__brkval;
  return (int)&stackTop - heapEnd;
}
