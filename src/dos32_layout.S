// Copyright 2026 ChickenParts contributors. All Rights Reserved.
// Licensed under the Apache License, Version 2.0; see COPYING.
//
// Image reserves for the NINJA_DOS32 build. The dos32 default (a 256 KB heap
// with a 64 KB stack directly above it) is too small: Ninja reads files
// through a 64 KB stack buffer and keeps the whole build graph on the heap.
// A stack overflow there silently corrupts the heap.

.globl __dos32_heap_size, __dos32_stack_size
.set __dos32_heap_size, 0x1000000   // 16 MB
.set __dos32_stack_size, 0x100000   // 1 MB
