# Third-party code and data

zysu is under the Apache License 2.0. These parts come from other projects and
keep their own licenses.

| Where | What | License | Text |
|---|---|---|
| LLVM, with Polly | Apache 2.0 with LLVM Exceptions | `llvm.txt`, `polly.txt` |
| code of others inside LLVM: BLAKE3, isl, imath, the regular expressions of Henry Spencer, xxHash, Unicode data | Apache 2.0 (BLAKE3), MIT (isl, imath), BSD (xxHash), Unicode | `blake3.txt`, `isl.txt`, `imath.txt`, `llvm-regex.txt`, `llvm-notices.txt` |
| LLD | Apache 2.0 with LLVM Exceptions | `lld.txt` |
| the sanitizer runtimes of compiler-rt | Apache 2.0 with LLVM Exceptions | `compiler-rt.txt` |
| Z3 | MIT | `z3.txt` |
| zstd | BSD, and MIT for divsufsort | `zstd-1.6.0.txt` (macOS), `zstd-1.4.8.txt` (Linux), `zstd-notices.txt` |
| on Linux: ICU | Unicode and others | `icu.txt` |
| on Linux: libbsd, libedit, libmd | BSD and others | `libbsd.txt`, `libedit.txt`, `libmd.txt` |
| on Linux: libffi, libxml2, ncurses | MIT and similar | `libffi.txt`, `libxml2.txt`, `ncurses.txt` |
| on Linux: liblzma | public domain | `liblzma.txt` |
| on Linux: zlib | zlib | `zlib.txt` |
| on Linux: libstdc++ and libgcc | GPL 3 with the GCC Runtime Library Exception, and MIT for fast_float | `gcc.txt`, `gpl-3.0.txt`, `gcc-runtime-exception.txt`, `fast_float.txt`; where the source is, `gcc-source.txt` |

The texts are in `third_party/licenses`, from the versions that are in the
release. They go inside the toolchain of each release, in the file
`licenses-<system>.tar.gz` next to it, and in `lib/zysu/licenses` with
`make install`. Who gives away a copy of an installed zysu gives that folder
with it.

A program made with zysu that uses TLS, QUIC, scrypt, or the encryption or the
signatures of `std.crypto` contains BoringSSL, and one that uses `std.net` names
or `std.regex` may contain Unicode data: give their licenses with it.

The table of `Zone.embedded` and `Zone.find` is made from the time zone database of
IANA, which is in the public domain and asks for nothing.
