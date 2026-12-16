#pragma once
#include <cstdint>

// Finds a byte pattern in the game's .text section.
// Pattern format: "48 89 5C 24 ?? 57" where ?? (or ?) matches any byte.
// Returns nullptr if the pattern is empty, malformed or not found.
void* sigscan(const char* pattern);

// For patterns that land on a CALL/JMP (E8/E9 xx xx xx xx): follow it to the target.
void* followRel32(void* instruction, int opcodeLen = 1);
