// The table with which a program says the function, the file and the line of a
// failure. It is made from what LLVM wrote about the lines, before the last
// link; that link gives it a place, and then only the addresses of the
// functions are written in it. std/src/internal/runtime/line_table.sz reads it.
//
// All the numbers have the lowest byte first. A header of 56 bytes: "zysuline",
// the version, the size of all of it, the check (64 bits), how many slots have
// an address, where the nodes start and how many they are, the same for the
// functions, where the entries start, where the texts start, and a zero.
//   slot      8 bytes: a function, as its distance from the table, sorted, and
//             where its entries are
//   node      8 bytes: 24 bits of the node around it, 16 of the line of its
//             call there, 24 of the function
//   function  12 bytes: its name and its file, in the texts, and its first line
//   entries   the size of the function and how many they are; then for each one
//             the bytes since the one before, the difference of node and the
//             difference of line, in groups of 7 bits
#pragma once

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/StringRef.h"

#include <string>
#include <vector>

struct LineTable {
  std::string bytes;
  std::vector<std::string> names; // the function of each slot, before it has an address
};

// FUNCTIONS is a file with a function on each line: its name in the objects, its
// name for a person, its file and its line, with a tab between them. KEPT is an
// executable with the functions that the linker keeps, or empty.
bool linesRead(llvm::StringRef functions, llvm::StringRef kept, llvm::ArrayRef<const char *> files, LineTable &made, std::string &said);

// Writes the addresses in the table of a program. SAID gets where the bytes that
// changed start in the file and how many they are, or what went wrong.
bool linesPlaced(llvm::StringRef program, llvm::StringRef names, std::string &said);
