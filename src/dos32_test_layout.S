// Copyright 2026 ChickenParts contributors. All Rights Reserved.
// Licensed under the Apache License, Version 2.0; see COPYING.
//
// Image reserves for NINJATST.EXE. DepsLogTest.LotsOfDeps keeps two graphs of
// 100,000 nodes each (more than 64K deps on purpose), which needs well over
// the 16 MB heap NINJA.EXE uses (src/dos32_layout.S). The guest runner boots
// with 64 MB.

.globl __dos32_heap_size, __dos32_stack_size
.set __dos32_heap_size, 0x2800000   // 40 MB
.set __dos32_stack_size, 0x100000   // 1 MB
