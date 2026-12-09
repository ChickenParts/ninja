// Copyright 2026 ChickenParts contributors. All Rights Reserved.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

// DOSCHILD.EXE: a child program for the DOS subprocess tests.
//
//   DOSCHILD exit N      exit with status N
//   DOSCHILD out N       write N bytes ('a'..'z' repeating) to stdout
//   DOSCHILD err TEXT    write TEXT to stderr and exit 1
//   DOSCHILD touch FILE  create FILE and exit 0

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char** argv) {
  if (argc < 3)
    return 2;
  if (strcmp(argv[1], "exit") == 0)
    return atoi(argv[2]);
  if (strcmp(argv[1], "out") == 0) {
    long count = atol(argv[2]);
    for (long i = 0; i < count; ++i)
      putchar('a' + static_cast<int>(i % 26));
    return fflush(stdout) == 0 ? 0 : 3;
  }
  if (strcmp(argv[1], "err") == 0) {
    fputs(argv[2], stderr);
    return 1;
  }
  if (strcmp(argv[1], "touch") == 0) {
    FILE* f = fopen(argv[2], "wb");
    if (!f)
      return 3;
    fclose(f);
    return 0;
  }
  return 2;
}
