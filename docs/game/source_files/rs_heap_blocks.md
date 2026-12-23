# rs_heap_blocks

## Data and bss

Defined `gRsHeapBase`, `gRsHeapTail`, `gRsHeapTotalFree`, `gRsHeapMaxAlloc` (0x80111260-0x80111270) after `struct RsHeapBlock`; removed the four externs. No aliases, no fillers. `check_func.py`: OBJECT MATCH.
